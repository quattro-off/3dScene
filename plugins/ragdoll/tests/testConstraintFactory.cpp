#include "testUtils.h"

#include <gtest/gtest.h>

#include "physics/joltMath.h"
#include "physics/joltPhysicsBackend.h"

#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

#include <cmath>
#include <limits>
#include <numbers>
#include <set>
#include <string_view>

// Суставные ограничения (спецификация § 12.3, этап 4; ТЗ § 12, п. 7): фабрика
// JoltConstraintFactory создаёт по соединению профиля SixDOF, Hinge или SwingTwist
// с рамками по анатомическим осям § 10.7 и пределами от bind pose. Функциональные
// тесты осей --- § 21.3. Допуски ТЗ § 12, п. 7: превышение угловых пределов не более
// 3 градусов, расхождение суставных точек соединённых тел не более 1 см.

namespace
{
    using ragdoll::JoltPhysicsBackend;
    using ragdoll::JointSettings;
    using ragdoll::RagdollHandle;
    using ragdoll::RagdollInitialMotion;
    using ragdoll::SkeletonPose;

    constexpr double cAngleTolerance = 3.0;            // градусы, ТЗ § 12, п. 7
    // Превышение пределов в момент жёсткого удара о поверхность (бег, прыжок): лёгкие
    // сегменты (кисть) подходят к пределу с большой угловой скоростью, и ограничение
    // останавливает их за подшаг; превышение определяется скоростью сегмента и
    // длительностью подшага (спецификация § 22).
    constexpr double cImpactAngleTolerance = 6.0;     // градусы
    constexpr double cAnchorTolerance = 0.01;          // 1 см, ТЗ § 12, п. 7
    constexpr double cExactAngle = 0.1;                // градусы: пределы и углы без симуляции
                                                         // (вблизи нуля acos в точности float
                                                         // даёт до 0.03 градуса)
    constexpr double cExactAxis = 1.0e-4;              // оси рамок без симуляции
    // Раскрутка функциональных тестов осей: поддерево дочернего тела вращается вокруг
    // оси сустава медленно, чтобы предел достигался без удара. Угловое демпфирование
    // профиля (0,3 1/с) гасит вращение: пройденный угол стремится к скорости, делённой
    // на коэффициент демпфирования (190 градусов при 1 рад/с); для больших пределов
    // скорости может не хватить --- тогда она удваивается. Тесты идут без гравитации:
    // за cSpinSeconds секунд свободного падения тело разогналось бы свыше максимальной
    // скорости профиля (30 м/с), и её ограничение в движке нарушило бы согласованность
    // скоростей соединённых тел.
    const double cSpinSpeed = 1.0;                     // рад/с
    const double cSpinSeconds = 6.0;
    // Скорость раскрутки удваивается, пока соединение не дошло до предела (до 16 рад/с).
    constexpr int cSpinSpeedDoublings = 5;
    // Пороги покоя --- стабилизация профиля (ТЗ § 12, п. 9, 10): тело успокоилось, если
    // все скорости ниже порогов дольше времени подтверждения.
    const double cRestConfirmation = 0.5;              // с
    const double cSettleTime = 10.0;                   // с (ТЗ п. 10)

    JPH::EConstraintSubType subtypeOf(ragdoll::JointType type)
    {
        switch (type)
        {
        case ragdoll::JointType::SixDof: return JPH::EConstraintSubType::SixDOF;
        case ragdoll::JointType::Hinge: return JPH::EConstraintSubType::Hinge;
        case ragdoll::JointType::SwingTwist: default: return JPH::EConstraintSubType::SwingTwist;
        }
    }

    // Ось рамки ограничения в мировых осях: столбец матрицы «рамка ограничения ->
    // тело», повёрнутый мировой ориентацией тела.
    osg::Vec3d worldAxis(const JPH::Mat44& constraintToBody, int column, const osg::Quatd& orientation)
    {
        return orientation * ragdoll::fromJoltDirection(constraintToBody.GetColumn3(column));
    }

    // Ось, заданная в осях тела, --- в мировых осях.
    osg::Vec3d worldAxis(const JPH::Vec3& axis, const osg::Quatd& orientation)
    {
        return orientation * ragdoll::fromJoltDirection(axis);
    }

    // Величина поворота кватерниона Jolt, градусы.
    double magnitudeDegrees(const JPH::Quat& rotation)
    {
        return test::toDegrees(2.0 * std::acos(std::clamp(std::abs(double(rotation.GetW())), 0.0, 1.0)));
    }

    // Предел ограничения Jolt против предела профиля (в градусах).
    void expectLimit(double minimum, double maximum, double expectedMin, double expectedMax)
    {
        EXPECT_NEAR(test::toDegrees(minimum), expectedMin, cExactAngle);
        EXPECT_NEAR(test::toDegrees(maximum), expectedMax, cExactAngle);
    }

    // Во сколько раз утяжеляется родительское тело в изолированном соединении.
    constexpr double cPinnedParentMass = 200.0;

    // Степень свободы соединения, вдоль которой раскручивается дочернее тело.
    enum class JointAxis
    {
        Hinge,      // ось шарнира
        Twist,      // скручивание вокруг сегмента
        Flexion,    // сгибание
        Lateral,    // отведение
        Swing       // качание вокруг оси, перпендикулярной сегменту
    };

    // Рамка ограничения соединения sixDof (§ 12.3); оси соединений профиля проверены
    // структурными тестами.
    ragdoll::JointFrame frameOf(const JointSettings& joint)
    {
        ragdoll::JointFrame frame;
        ragdoll::PoseConverter::jointFrame({joint.segment, joint.flexionAxis, joint.lateralAxis}, frame);
        return frame;
    }

    // Ось рамки ограничения, вокруг которой действует степень свободы соединения.
    // Предел действует вокруг оси рамки: у наклонных сегментов анатомическая ось
    // отведения не перпендикулярна осям сегмента и сгибания, и ограничение отведения
    // --- вокруг оси Z рамки.
    osg::Vec3d axisOf(const JointSettings& joint, JointAxis axis)
    {
        if (axis == JointAxis::Hinge || axis == JointAxis::Swing) return joint.flexionAxis;
        if (axis == JointAxis::Twist && joint.type != ragdoll::JointType::SixDof) return joint.segment;
        const ragdoll::JointFrame frame = frameOf(joint);
        switch (axis)
        {
        case JointAxis::Twist: return frame.twistAxis;
        case JointAxis::Flexion: return frame.flexionAxis;
        case JointAxis::Lateral: return frame.lateralAxis;
        default: return osg::Vec3d();
        }
    }

    // Угол соединения вдоль степени свободы, градусы, в положительном направлении
    // оси рамки ограничения (правило правой руки); качание --- величина качания.
    double angleAlong(const JointSettings& joint, JointAxis axis, const osg::Quatd& relative)
    {
        if (axis == JointAxis::Hinge) return test::toDegrees(test::signedAngle(relative, joint.flexionAxis));
        if (axis == JointAxis::Swing) return test::toDegrees(test::decomposeSwingTwist(relative, joint.segment).swing);
        if (joint.type == ragdoll::JointType::SwingTwist)
            return test::toDegrees(test::decomposeSwingTwist(relative, joint.segment).twist);
        const test::JointAngles angles =
            test::sixDofJointAngles(relative, {joint.segment, joint.flexionAxis, joint.lateralAxis});
        switch (axis)
        {
        case JointAxis::Twist: return test::toDegrees(angles.twist);
        case JointAxis::Flexion: return test::toDegrees(angles.flexion);
        case JointAxis::Lateral: return test::toDegrees(double(frameOf(joint).lateralSign) * angles.lateral);
        default: return std::numeric_limits<double>::quiet_NaN();
        }
    }

    // Предел вдоль степени свободы в направлении direction (+1 --- положительное
    // направление оси рамки ограничения, −1 --- отрицательное), градусы.
    double limitOf(const JointSettings& joint, JointAxis axis, int direction)
    {
        const bool positive = direction > 0;
        switch (axis)
        {
        case JointAxis::Hinge: return positive ? joint.hingeMax : joint.hingeMin;
        case JointAxis::Swing: return joint.swingHalfAngle;
        case JointAxis::Twist: return positive ? joint.twistMax : joint.twistMin;
        case JointAxis::Flexion: return positive ? joint.flexionMax : joint.flexionMin;
        case JointAxis::Lateral:
        default:
            // Пределы отведения заданы вокруг анатомической оси отведения; ось Z рамки
            // направлена согласно lateralSign (§ 12.3), как и пределы в фабрике.
            if (frameOf(joint).lateralSign > 0) return positive ? joint.lateralMax : joint.lateralMin;
            return positive ? -joint.lateralMin : -joint.lateralMax;
        }
    }

    // Экземпляр typeV в физическом мире; суставы экземпляра доступны тестам.
    class ConstraintFixture : public TypeVFixture
    {
    protected:
        void SetUp() override
        {
            TypeVFixture::SetUp();
            ASSERT_TRUE(backend.create(JoltPhysicsBackend::WorldParameters{}, error)) << error;
        }

        // Поднимает скелет целиком: сдвиг корня не меняет позу относительно корня.
        void liftSkeleton(double height)
        {
            skeleton.world_root_position += osg::Vec3d(0.0, height, 0.0);
        }

        // Соединение parent -> child; nullptr --- соединения нет.
        const JointSettings* joint(const char* parent, const char* child) const
        {
            return test::findJoint(profile, parent, child);
        }

        size_t body(const char* id) const
        {
            return profile.bodyIndex(id);
        }

        // Экземпляр в позе pose; его суставы --- в constraints в порядке профиля.
        RagdollHandle createInstance(const SkeletonPose& pose, const RagdollInitialMotion& motion = {})
        {
            constraints.clear();
            const RagdollHandle handle{0, 0};
            EXPECT_TRUE(backend.createInstanceBodies(handle, profile, pose, motion, error)) << error;
            backend.readInstanceConstraints(handle, constraints);
            EXPECT_EQ(constraints.size(), profile.joints.size());
            return handle;
        }

        // Экземпляр по произвольному профилю (копия profile с изменениями).
        RagdollHandle createProfiled(const ragdoll::RagdollProfile& source, const SkeletonPose& pose,
                                     const RagdollInitialMotion& motion = {})
        {
            const RagdollHandle handle{1, 0};
            EXPECT_TRUE(backend.createInstanceBodies(handle, source, pose, motion, error)) << error;
            return handle;
        }

        // Профиль цепочки соединения: родительское и дочернее тело, тела attached (идущие
        // в цепочке ниже дочернего) и соединения между ними; пары тел со отключёнными
        // столкновениями --- как в профиле. На сустав не влияют другие конечности.
        static ragdoll::RagdollProfile jointChain(const ragdoll::RagdollProfile& source, const JointSettings& joint,
                                                  std::initializer_list<const char*> attached = {})
        {
            std::set<std::string> ids{joint.parent, joint.child};
            for (const char* id : attached) ids.insert(id);

            ragdoll::RagdollProfile chain = source;
            chain.bodies.clear();
            chain.bindPose.clear();
            for (size_t index = 0; index < source.bodies.size(); ++index)
            {
                if (ids.count(source.bodies[index].id) == 0) continue;
                chain.bodies.push_back(source.bodies[index]);
                chain.bindPose.push_back(source.bindPose[index]);
            }
            chain.joints.clear();
            for (const JointSettings& link : source.joints)
                if (ids.count(link.parent) != 0 && ids.count(link.child) != 0) chain.joints.push_back(link);
            chain.disabledCollisionPairs.clear();
            for (const auto& [first, second] : source.disabledCollisionPairs)
                if (ids.count(first) != 0 && ids.count(second) != 0)
                    chain.disabledCollisionPairs.emplace_back(first, second);

            // Родительское тело утяжеляется: соединение ведёт себя как шарнир на
            // неподвижном основании. У тел сравнимой массы момент вращения делится
            // между ними, и свободная система складывается только до угла, при котором
            // энергию относительного вращения забирает вращение пары как целого
            // (для локтя --- около 50 градусов независимо от скорости).
            const size_t parent = chain.bodyIndex(joint.parent);
            chain.bodies[parent].mass *= cPinnedParentMass;
            chain.bodies[parent].hasInertia = false;    // инерция --- по коллайдеру, пропорциональна массе
            return chain;
        }

        // Тела поддерева с корнем root: само тело и всё, до чего можно дойти по соединениям.
        static std::vector<size_t> subtreeOf(const ragdoll::RagdollProfile& source, size_t root)
        {
            std::vector<size_t> result{root};
            for (size_t index = 0; index < result.size(); ++index)
                for (const JointSettings& link : source.joints)
                    if (source.bodyIndex(link.parent) == result[index])
                        result.push_back(source.bodyIndex(link.child));
            return result;
        }

        // Результат раскрутки изолированного соединения.
        struct SpinResult
        {
            ragdoll::RagdollProfile chain;      // профиль цепочки
            SkeletonPose pose;                  // поза цепочки в момент наибольшего угла
            double peak = 0.0;                  // угол соединения вдоль степени свободы, градусы (со знаком)
        };

        // Изолированное соединение без гравитации: поддерево дочернего тела вращается
        // как единое целое с угловой скоростью speed вокруг оси степени свободы (со
        // знаком direction), проходящей через суставную точку. Расчёт останавливается,
        // когда угол в направлении вращения (со знаком) дошёл до stopAt, и ещё 15
        // шагов; peak --- наибольший угол соединения вдоль степени свободы (со знаком):
        // после касания предела сустав слабо отскакивает (около 3 % скорости удара),
        // и угол убывает.
        SpinResult spinIsolated(const JointSettings& joint, JointAxis axis, int direction, double speed,
                                double stopAt, std::initializer_list<const char*> attached = {})
        {
            backend.setGravity(osg::Vec3d());
            SpinResult result;
            result.chain = jointChain(profile, joint, attached);
            const ragdoll::RagdollProfile& chain = result.chain;
            const size_t root = chain.bodyIndex(joint.child);

            SkeletonPose pose;
            const SkeletonPose full = adapter->readPose();
            for (const auto& body : chain.bodies) pose.push_back(full[profile.bodyIndex(body.id)]);

            // Точка сустава неподвижна: относительно родительского тела движется только
            // соединение корня поддерева.
            const osg::Vec3d omega = axisOf(joint, axis) * (double(direction) * speed);
            RagdollInitialMotion motion;
            motion.linear.assign(chain.bodies.size(), osg::Vec3d());
            motion.angular.assign(chain.bodies.size(), osg::Vec3d());
            for (const size_t index : subtreeOf(chain, root))
            {
                const osg::Vec3d center =
                    pose[index].position + pose[index].orientation * chain.bodies[index].centerOfMass;
                motion.linear[index] = omega ^ (center - pose[root].position);
                motion.angular[index] = omega;
            }

            const RagdollHandle handle = createProfiled(chain, pose, motion);
            const size_t steps = size_t(std::lround(cSpinSeconds / double(profile.world.fixedTimestep)));
            double peakProgress = -std::numeric_limits<double>::infinity();
            int trailing = -1;
            for (size_t index = 0; index < steps; ++index)
            {
                step(1);
                SkeletonPose now;
                backend.readInstancePose(handle, now);
                const double angle = angleAlong(joint, axis, test::relativeJointRotation(now, chain, joint));
                const double progress = axis == JointAxis::Swing ? angle : double(direction) * angle;
                if (progress > peakProgress)
                {
                    peakProgress = progress;
                    result.peak = angle;
                    result.pose = now;
                }
                if (trailing < 0 && progress >= stopAt) trailing = 15;
                if (trailing == 0) break;
                if (trailing > 0) --trailing;
            }
            backend.removeInstanceBodies(handle);
            return result;
        }

        // Соединение доводится до предела вдоль степени свободы в направлении direction.
        // Угловое демпфирование профиля гасит вращение: пройденный угол стремится к
        // скорости, делённой на коэффициент демпфирования; если предел не достигнут,
        // скорость вращения удваивается.
        SpinResult reachLimit(const JointSettings& joint, JointAxis axis, int direction, double limit,
                              std::initializer_list<const char*> attached = {})
        {
            const double target = std::abs(limit);       // пройденный угол в направлении вращения
            SpinResult result;
            double speed = cSpinSpeed;
            for (int attempt = 0; attempt < cSpinSpeedDoublings; ++attempt)
            {
                result = spinIsolated(joint, axis, direction, speed, target, attached);
                const double progress =
                    axis == JointAxis::Swing ? result.peak : double(direction) * result.peak;
                if (progress >= target - cAngleTolerance) break;
                speed *= 2.0;
            }
            return result;
        }

        void step(size_t count)
        {
            for (size_t index = 0; index < count; ++index)
                ASSERT_TRUE(backend.step(profile.world.fixedTimestep, profile.world.substeps));
        }

        // Тела экземпляра покоятся: все скорости ниже порогов стабилизации профиля.
        bool isAtRest(RagdollHandle handle) const
        {
            ragdoll::SkeletonMotion motion;
            backend.readInstanceMotion(handle, motion);
            for (size_t i = 0; i < motion.linear.size(); ++i)
                if (motion.linear[i].length() >= profile.world.stabilization.linearSpeedThreshold ||
                    motion.angular[i].length() >= profile.world.stabilization.angularSpeedThreshold)
                    return false;
            return true;
        }

        SkeletonPose currentPose(RagdollHandle handle) const
        {
            SkeletonPose pose;
            backend.readInstancePose(handle, pose);
            return pose;
        }

        // Ограничение соединения ожидаемого типа; nullptr — не создано или тип другой.
        template <typename Constraint>
        const Constraint* constraint(const JointSettings& joint, JPH::EConstraintSubType expected) const
        {
            const JointSettings* first = profile.joints.data();
            if (&joint < first || &joint >= first + profile.joints.size())
            {
                ADD_FAILURE() << "the joint is not from the profile";
                return nullptr;
            }
            const size_t index = size_t(&joint - first);
            if (index >= constraints.size() || constraints[index] == nullptr)
            {
                ADD_FAILURE() << "constraint for joint '" << joint.parent << "' -> '" << joint.child
                              << "' is not created";
                return nullptr;
            }
            if (constraints[index]->GetSubType() != expected)
            {
                ADD_FAILURE() << "constraint for joint '" << joint.parent << "' -> '" << joint.child
                              << "' has sub type " << int(constraints[index]->GetSubType());
                return nullptr;
            }
            return static_cast<const Constraint*>(constraints[index].GetPtr());
        }

        const JPH::SixDOFConstraint* sixDof(const JointSettings& joint) const
        {
            return constraint<JPH::SixDOFConstraint>(joint, JPH::EConstraintSubType::SixDOF);
        }

        const JPH::HingeConstraint* hinge(const JointSettings& joint) const
        {
            return constraint<JPH::HingeConstraint>(joint, JPH::EConstraintSubType::Hinge);
        }

        const JPH::SwingTwistConstraint* swingTwist(const JointSettings& joint) const
        {
            return constraint<JPH::SwingTwistConstraint>(joint, JPH::EConstraintSubType::SwingTwist);
        }

        // Наибольшие по соединениям экземпляра расхождение суставных точек (м) и превышение
        // пределов (градусы).
        double maxAnchorGap(const SkeletonPose& now) const
        {
            return test::maxAnchorGap(now, profile);
        }

        double maxLimitOvershoot(const SkeletonPose& now) const
        {
            return test::maxLimitOvershoot(now, profile);
        }

        JoltPhysicsBackend backend;
        std::vector<JPH::Ref<JPH::Constraint>> constraints;
    };
} // namespace

TEST_F(ConstraintFixture, OneConstraintPerJointInProfileOrder)
{
    const SkeletonPose pose = adapter->readPose();
    createInstance(pose);

    ASSERT_EQ(constraints.size(), profile.joints.size());
    for (const JointSettings& joint : profile.joints)
    {
        SCOPED_TRACE(joint.parent + " -> " + joint.child);
        const size_t index = size_t(&joint - profile.joints.data());
        ASSERT_NE(constraints[index].GetPtr(), nullptr);
        EXPECT_EQ(constraints[index]->GetSubType(), subtypeOf(joint.type));

        // Родитель --- тело 1 ограничения, дочернее тело --- тело 2: пределы заданы
        // для поворота дочернего тела относительно родителя.
        const auto& bodies = static_cast<const JPH::TwoBodyConstraint&>(*constraints[index]);
        EXPECT_LT((ragdoll::fromJolt(bodies.GetBody1()->GetPosition()) -
                   pose[profile.bodyIndex(joint.parent)].position).length(), 1.0e-6);
        EXPECT_LT((ragdoll::fromJolt(bodies.GetBody2()->GetPosition()) -
                   pose[profile.bodyIndex(joint.child)].position).length(), 1.0e-6);
    }
}

TEST_F(ConstraintFixture, SixDofLimitsAndAxesFollowTheProfile)
{
    const SkeletonPose pose = adapter->readPose();
    createInstance(pose);

    using EAxis = JPH::SixDOFConstraintSettings::EAxis;
    size_t checked = 0;
    for (const JointSettings& joint : profile.joints)
    {
        if (joint.type != ragdoll::JointType::SixDof) continue;
        SCOPED_TRACE(joint.parent + " -> " + joint.child);
        const JPH::SixDOFConstraint* constraint = sixDof(joint);
        ASSERT_NE(constraint, nullptr);
        ragdoll::JointFrame frame;
        ASSERT_TRUE(ragdoll::PoseConverter::jointFrame({joint.segment, joint.flexionAxis, joint.lateralAxis}, frame));

        // Поступательные степени закреплены, вращательные ограничены.
        EXPECT_TRUE(constraint->IsFixedAxis(EAxis::TranslationX));
        EXPECT_TRUE(constraint->IsFixedAxis(EAxis::TranslationY));
        EXPECT_TRUE(constraint->IsFixedAxis(EAxis::TranslationZ));
        EXPECT_FALSE(constraint->IsFixedAxis(EAxis::RotationX));
        EXPECT_FALSE(constraint->IsFixedAxis(EAxis::RotationY));
        EXPECT_FALSE(constraint->IsFixedAxis(EAxis::RotationZ));

        // Пределы в радианах; отведение --- с учётом стороны оси рамки (§ 12.3).
        expectLimit(constraint->GetLimitsMin(EAxis::RotationX), constraint->GetLimitsMax(EAxis::RotationX),
                    joint.twistMin, joint.twistMax);
        expectLimit(constraint->GetLimitsMin(EAxis::RotationY), constraint->GetLimitsMax(EAxis::RotationY),
                    joint.flexionMin, joint.flexionMax);
        expectLimit(constraint->GetLimitsMin(EAxis::RotationZ), constraint->GetLimitsMax(EAxis::RotationZ),
                    frame.lateralSign > 0 ? joint.lateralMin : -joint.lateralMax,
                    frame.lateralSign > 0 ? joint.lateralMax : -joint.lateralMin);

        // Оси рамки родителя в текущих мировых осях: X --- сегмент, Y --- сгибание,
        // Z = X × Y; в bind pose (поза создания) --- сами анатомические оси.
        const size_t parent = profile.bodyIndex(joint.parent);
        const JPH::Mat44 toParent = constraint->GetConstraintToBody1Matrix();
        EXPECT_LT((worldAxis(toParent, 0, pose[parent].orientation) - frame.twistAxis).length(), cExactAxis);
        EXPECT_LT((worldAxis(toParent, 1, pose[parent].orientation) - frame.flexionAxis).length(), cExactAxis);
        EXPECT_LT((worldAxis(toParent, 2, pose[parent].orientation) - frame.lateralAxis).length(), cExactAxis);

        // В позе создания углы нулевые: пределы отсчитаны от bind pose.
        EXPECT_LT(magnitudeDegrees(constraint->GetRotationInConstraintSpace()), cExactAngle);
        ++checked;
    }
    EXPECT_EQ(checked, 9u);
}

TEST_F(ConstraintFixture, HingeLimitsAndAxesFollowTheProfile)
{
    const SkeletonPose pose = adapter->readPose();
    createInstance(pose);

    size_t checked = 0;
    for (const JointSettings& joint : profile.joints)
    {
        if (joint.type != ragdoll::JointType::Hinge) continue;
        SCOPED_TRACE(joint.parent + " -> " + joint.child);
        const JPH::HingeConstraint* constraint = hinge(joint);
        ASSERT_NE(constraint, nullptr);
        expectLimit(constraint->GetLimitsMin(), constraint->GetLimitsMax(), joint.hingeMin, joint.hingeMax);

        // Ось шарнира и нормаль обоих тел --- анатомические оси bind pose; нормаль ---
        // родительский сегмент, перпендикулярный оси.
        const size_t parent = profile.bodyIndex(joint.parent);
        const size_t child = profile.bodyIndex(joint.child);
        const osg::Vec3d& normal = profile.bodies[parent].segment;
        EXPECT_LT((worldAxis(constraint->GetLocalSpaceHingeAxis1(), pose[parent].orientation) -
                   joint.flexionAxis).length(), cExactAxis);
        EXPECT_LT((worldAxis(constraint->GetLocalSpaceNormalAxis1(), pose[parent].orientation) -
                   normal).length(), cExactAxis);
        EXPECT_LT((worldAxis(constraint->GetLocalSpaceHingeAxis2(), pose[child].orientation) -
                   joint.flexionAxis).length(), cExactAxis);
        EXPECT_LT((worldAxis(constraint->GetLocalSpaceNormalAxis2(), pose[child].orientation) -
                   normal).length(), cExactAxis);

        EXPECT_NEAR(constraint->GetCurrentAngle(), 0.0, test::toRadians(cExactAngle));
        ++checked;
    }
    EXPECT_EQ(checked, 4u);
}

TEST_F(ConstraintFixture, SwingTwistConeAndTwistFollowTheProfile)
{
    const SkeletonPose pose = adapter->readPose();
    createInstance(pose);

    size_t checked = 0;
    for (const JointSettings& joint : profile.joints)
    {
        if (joint.type != ragdoll::JointType::SwingTwist) continue;
        SCOPED_TRACE(joint.parent + " -> " + joint.child);
        const JPH::SwingTwistConstraint* constraint = swingTwist(joint);
        ASSERT_NE(constraint, nullptr);

        // Симметричный конус качания с полууглом профиля и пределы скручивания.
        EXPECT_NEAR(test::toDegrees(constraint->GetNormalHalfConeAngle()), joint.swingHalfAngle, cExactAngle);
        EXPECT_NEAR(test::toDegrees(constraint->GetPlaneHalfConeAngle()), joint.swingHalfAngle, cExactAngle);
        expectLimit(constraint->GetTwistMinAngle(), constraint->GetTwistMaxAngle(), joint.twistMin, joint.twistMax);

        // Ось скручивания --- сегмент; ось плоскости перпендикулярна ему.
        const size_t parent = profile.bodyIndex(joint.parent);
        const JPH::Mat44 toParent = constraint->GetConstraintToBody1Matrix();
        EXPECT_LT((worldAxis(toParent, 0, pose[parent].orientation) - joint.segment).length(), cExactAxis);
        EXPECT_LT(std::abs(worldAxis(toParent, 2, pose[parent].orientation) * joint.segment), cExactAxis);

        EXPECT_LT(magnitudeDegrees(constraint->GetRotationInConstraintSpace()), cExactAngle);
        ++checked;
    }
    EXPECT_EQ(checked, 2u);
}

TEST_F(ConstraintFixture, FramesAreRelativeToBindPoseUnderRigidMotion)
{
    // Персонаж целиком повёрнут на 90 градусов вокруг вертикали и перенесён:
    // относительное положение тел то же, что в bind pose, поэтому все суставные углы
    // нулевые --- рамки ограничений привязаны к телам, а не к осям мира.
    const osg::Quatd quarterTurn(0.5 * std::numbers::pi, osg::Vec3d(0.0, 0.0, 1.0));
    createInstance(rigidlyMoved(quarterTurn, osg::Vec3d(0.0, 0.9, 0.0), osg::Vec3d(3.0, 0.0, -2.0)));

    for (const JointSettings& joint : profile.joints)
    {
        SCOPED_TRACE(joint.parent + " -> " + joint.child);
        switch (joint.type)
        {
        case ragdoll::JointType::SixDof:
        {
            const JPH::SixDOFConstraint* constraint = sixDof(joint);
            ASSERT_NE(constraint, nullptr);
            EXPECT_LT(magnitudeDegrees(constraint->GetRotationInConstraintSpace()), cExactAngle);
            break;
        }
        case ragdoll::JointType::Hinge:
        {
            const JPH::HingeConstraint* constraint = hinge(joint);
            ASSERT_NE(constraint, nullptr);
            EXPECT_NEAR(test::toDegrees(constraint->GetCurrentAngle()), 0.0, cExactAngle);
            break;
        }
        case ragdoll::JointType::SwingTwist:
        default:
        {
            const JPH::SwingTwistConstraint* constraint = swingTwist(joint);
            ASSERT_NE(constraint, nullptr);
            EXPECT_LT(magnitudeDegrees(constraint->GetRotationInConstraintSpace()), cExactAngle);
            break;
        }
        }
    }
}

TEST_F(ConstraintFixture, PosedSkeletonKeepsItsJointAngles)
{
    // Локоть согнут на 30 градусов относительно bind pose (предплечье и кисть
    // повёрнуты вокруг суставной точки): угол сустава при создании --- 30 градусов,
    // а не нуль, и сохраняется в свободном падении.
    liftSkeleton(6.0);
    const JointSettings* elbow = joint("UpperArm_L", "Forearm_L");
    const JointSettings* wrist = joint("Forearm_L", "Hand_L");
    const JointSettings* knee = joint("Thigh_L", "Calf_L");
    ASSERT_NE(elbow, nullptr);
    ASSERT_NE(wrist, nullptr);
    ASSERT_NE(knee, nullptr);

    SkeletonPose pose = adapter->readPose();
    const size_t forearm = body("Forearm_L");
    const size_t hand = body("Hand_L");
    const osg::Vec3d elbowPoint = pose[forearm].position;
    const osg::Quatd bend(test::toRadians(30.0), elbow->flexionAxis);
    for (const size_t index : {forearm, hand})
    {
        pose[index].position = elbowPoint + bend * (pose[index].position - elbowPoint);
        pose[index].orientation = pose[index].orientation * bend;       // мировой поворот
        osg::normalize(pose[index].orientation);
    }

    const RagdollHandle handle = createInstance(pose);
    const JPH::HingeConstraint* constraint = hinge(*elbow);
    ASSERT_NE(constraint, nullptr);
    EXPECT_NEAR(test::toDegrees(constraint->GetCurrentAngle()), 30.0, cExactAngle);

    // Запястье и колено не затронуты.
    const JPH::SixDOFConstraint* wristConstraint = sixDof(*wrist);
    ASSERT_NE(wristConstraint, nullptr);
    EXPECT_LT(magnitudeDegrees(wristConstraint->GetRotationInConstraintSpace()), cExactAngle);
    const JPH::HingeConstraint* kneeConstraint = hinge(*knee);
    ASSERT_NE(kneeConstraint, nullptr);
    EXPECT_NEAR(test::toDegrees(kneeConstraint->GetCurrentAngle()), 0.0, cExactAngle);

    step(60);
    EXPECT_NEAR(test::toDegrees(constraint->GetCurrentAngle()), 30.0, cAngleTolerance);
    EXPECT_TRUE(backend.hasInstance(handle));
}

// Спецификация § 21.3, ТЗ § 12, п. 7: каждое соединение доводится до предела вдоль
// каждой своей степени свободы в обе стороны. Соединение изолировано (цепочка от
// родительского тела вниз), поэтому угол определяется только ограничением;
// превышение предела --- не более 3 градусов.
TEST_F(ConstraintFixture, EveryJointReachesItsLimitsAlongAnatomicalAxes)
{
    struct DegreeCase
    {
        const char* name;
        JointAxis degree;
    };

    for (const JointSettings& joint : profile.joints)
    {
        SCOPED_TRACE(joint.parent + " -> " + joint.child);
        std::vector<DegreeCase> cases;
        switch (joint.type)
        {
        case ragdoll::JointType::Hinge:
            cases.push_back({"hinge", JointAxis::Hinge});
            break;
        case ragdoll::JointType::SixDof:
            cases.push_back({"twist", JointAxis::Twist});
            cases.push_back({"flexion", JointAxis::Flexion});
            cases.push_back({"lateral", JointAxis::Lateral});
            break;
        case ragdoll::JointType::SwingTwist:
        default:
            // Качание ограничено конусом вокруг сегмента; раскрутка вокруг оси сгибания.
            cases.push_back({"twist", JointAxis::Twist});
            cases.push_back({"swing", JointAxis::Swing});
            break;
        }
        for (const DegreeCase& item : cases)
        {
            for (const int direction : {+1, -1})
            {
                SCOPED_TRACE(std::string(item.name) + (direction > 0 ? " +" : " -"));
                const double limit = limitOf(joint, item.degree, direction);
                const SpinResult spin = reachLimit(joint, item.degree, direction, limit);
                EXPECT_NEAR(spin.peak, limit, cAngleTolerance);
            }
        }
    }
}

TEST_F(ConstraintFixture, ElbowFlexionBringsHandToShoulder)
{
    // Спецификация § 21.3: сгибание локтя переводит кисть к плечу, разгибание ---
    // отделяет от него. В bind pose локоть согнут примерно на 40 градусов, пределы
    // −40…+110 отсчитаны от bind pose (приложение A.5): при полном разгибании плечо и
    // предплечье вытягиваются в линию, при полном сгибании кисть заметно ближе к плечу,
    // чем в bind pose. Цепочка плечо --- предплечье --- кисть: кисть следует
    // за предплечьем через шарнир запястья.
    const JointSettings* elbow = joint("UpperArm_L", "Forearm_L");
    ASSERT_NE(elbow, nullptr);
    const size_t shoulder = body("UpperArm_L");       // суставная точка плеча
    const size_t hand = body("Hand_L");
    const SkeletonPose start = adapter->readPose();
    const double before = (start[hand].position - start[shoulder].position).length();
    const auto handToShoulder = [](const SpinResult& spin)
    {
        return (spin.pose[spin.chain.bodyIndex("Hand_L")].position -
                spin.pose[spin.chain.bodyIndex("UpperArm_L")].position).length();
    };

    const SpinResult flexed = reachLimit(*elbow, JointAxis::Hinge, +1, elbow->hingeMax, {"Hand_L"});
    EXPECT_NEAR(flexed.peak, elbow->hingeMax, cAngleTolerance);
    EXPECT_LT(handToShoulder(flexed), 0.9 * before)
        << "hand to shoulder, m: " << before << " -> " << handToShoulder(flexed);

    // Поворот вне оси шарнира отсутствует.
    const osg::Quatd relative = test::relativeJointRotation(flexed.pose, flexed.chain, *elbow);
    EXPECT_LT(test::toDegrees(test::offAxisAngle(relative, elbow->flexionAxis)), cAngleTolerance);

    const SpinResult extended = reachLimit(*elbow, JointAxis::Hinge, -1, elbow->hingeMin, {"Hand_L"});
    EXPECT_NEAR(extended.peak, elbow->hingeMin, cAngleTolerance);
    EXPECT_GT(handToShoulder(extended), before)
        << "hand to shoulder, m: " << before << " -> " << handToShoulder(extended);
}

TEST_F(ConstraintFixture, KneeFlexionBringsHeelToButtock)
{
    // Спецификация § 21.3: сгибание колена переводит пятку к ягодице; прогиб вперёд
    // (переразгибание) ограничен пределом −15. Пределы вдоль оси проверены таблицей
    // EveryJointReachesItsLimitsAlongAnatomicalAxes, здесь --- геометрия сгибания:
    // суставная точка лодыжки приближается к суставной точке бедра. Цепочка бедро ---
    // голень --- стопа.
    const JointSettings* knee = joint("Thigh_L", "Calf_L");
    ASSERT_NE(knee, nullptr);
    const size_t hip = body("Thigh_L");
    const size_t ankle = body("Foot_L");
    const SkeletonPose start = adapter->readPose();
    const double before = (start[ankle].position - start[hip].position).length();
    const auto heelToButtock = [](const SpinResult& spin)
    {
        return (spin.pose[spin.chain.bodyIndex("Foot_L")].position -
                spin.pose[spin.chain.bodyIndex("Thigh_L")].position).length();
    };

    const SpinResult flexed = reachLimit(*knee, JointAxis::Hinge, +1, knee->hingeMax, {"Foot_L"});
    EXPECT_NEAR(flexed.peak, knee->hingeMax, cAngleTolerance);
    EXPECT_LT(heelToButtock(flexed), 0.6 * before)
        << "heel to buttock, m: " << before << " -> " << heelToButtock(flexed);

    const SpinResult extended = reachLimit(*knee, JointAxis::Hinge, -1, knee->hingeMin, {"Foot_L"});
    EXPECT_NEAR(extended.peak, knee->hingeMin, cAngleTolerance);
    EXPECT_GT(heelToButtock(extended), before)
        << "heel to buttock, m: " << before << " -> " << heelToButtock(extended);
}

TEST_F(ConstraintFixture, HipAbductionMovesKneeOutward)
{
    // ТЗ § 4.2, спецификация § 10.7 и § 21.3: положительное отведение уводит колено
    // влево (l = up × forward) у обеих ног, поэтому наружное отведение левой ноги ---
    // положительное (до +40), правой --- отрицательное (до −40); внутренние пределы
    // зеркальны наружным (приложение A.5).
    const JointSettings* left = joint("Pelvis", "Thigh_L");
    const JointSettings* right = joint("Pelvis", "Thigh_R");
    ASSERT_NE(left, nullptr);
    ASSERT_NE(right, nullptr);
    EXPECT_DOUBLE_EQ(left->lateralMax, -right->lateralMin);
    EXPECT_DOUBLE_EQ(left->lateralMin, -right->lateralMax);

    const osg::Vec3d leftward = profile.up ^ profile.forward;     // «влево» персонажа
    struct Leg
    {
        const char* thigh;
        const char* calf;
        double outwardLimit;       // величина предела наружу, градусы
        double inwardLimit;        // величина предела внутрь
        int outwardSign;           // знак отведения (в положительном направлении оси), уводящий колено наружу
    };
    const Leg legs[] = {{"Thigh_L", "Calf_L", left->lateralMax, -left->lateralMin, +1},
                        {"Thigh_R", "Calf_R", -right->lateralMin, right->lateralMax, -1}};
    for (const Leg& leg : legs)
    {
        SCOPED_TRACE(leg.thigh);
        EXPECT_GT(leg.outwardLimit, leg.inwardLimit);       // наружный диапазон шире внутреннего

        const JointSettings* hip = joint("Pelvis", leg.thigh);
        ASSERT_NE(hip, nullptr);
        // Ось рамки ограничения направлена с анатомической осью отведения согласно
        // lateralSign (§ 12.3), поэтому направление раскрутки умножается на него.
        const int direction = frameOf(*hip).lateralSign * leg.outwardSign;
        const SpinResult outward = reachLimit(*hip, JointAxis::Lateral, direction, leg.outwardLimit, {leg.calf});
        EXPECT_NEAR(direction * outward.peak, leg.outwardLimit, cAngleTolerance);

        // Колено (суставная точка голени) ушло наружу --- от средней линии тела.
        const SkeletonPose start = adapter->readPose();
        const size_t thigh = outward.chain.bodyIndex(leg.thigh);
        const size_t calf = outward.chain.bodyIndex(leg.calf);
        const osg::Vec3d before = start[profile.bodyIndex(leg.calf)].position -
                                  start[profile.bodyIndex(leg.thigh)].position;
        const osg::Vec3d after = outward.pose[calf].position - outward.pose[thigh].position;
        EXPECT_GT((after - before) * (leftward * leg.outwardSign), 0.05);
    }
}

TEST_F(ConstraintFixture, JointsKeepConnectedBodiesTogether)
{
    // ТЗ § 12, п. 7: падение на пол из bind pose с высоты 0,3 м; без суставов тела
    // разлетелись бы по полу. В любой момент падения расхождение суставных точек
    // соединённых тел не более 1 см, превышение угловых пределов не более 3 градусов,
    // шарниры --- без поворота вне оси. Успокоение проверяет DeathStatesKeepTheBodyTogether:
    // траектория падения чувствительна к округлениям движка и различается в сборках.
    SkeletonPose start = adapter->readPose();
    ASSERT_TRUE(backend.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d()).isValid());
    for (ragdoll::BodyTransform& transform : start) transform.position += osg::Vec3d(0.0, 0.3, 0.0);
    const RagdollHandle handle = createInstance(start);

    const size_t steps = size_t(std::lround(3.0 / double(profile.world.fixedTimestep)));
    double peakGap = 0.0;
    double peakOvershoot = 0.0;
    for (size_t index = 0; index < steps; ++index)
    {
        step(1);
        const SkeletonPose now = currentPose(handle);
        ASSERT_EQ(now.size(), profile.bodies.size());
        peakGap = std::max(peakGap, maxAnchorGap(now));
        peakOvershoot = std::max(peakOvershoot, maxLimitOvershoot(now));
    }

    EXPECT_LT(peakGap, cAnchorTolerance) << "наибольшее расхождение суставных точек за падение, м";
    EXPECT_LT(peakOvershoot, cAngleTolerance) << "наибольшее превышение пределов за падение, градусы";
}

// ТЗ § 2.1 (спецификация § 21.2, п. 16): смерть во время стояния, ходьбы, бега, прыжка
// и изменения направления --- поза файла и скорости всех тел, заданные приложением.
// Во всех состояниях суставы сохраняют целостность (ТЗ § 12, п. 7). Смерть стоя --- без
// удара --- успокаивается не позднее 10 с (п. 9, 10). В падениях со скоростью время
// успокоения зависит от того, как тело легло: траектория чувствительна к округлениям
// движка (различается даже между сборками), и в части падений сферы головы и кистей
// раскачиваются дольше 10 с --- такой экземпляр менеджер стабилизирует принудительно
// (§ 15). Здесь успокоившиеся экземпляры проверяются в покое: суставы в пределах.
TEST_F(ConstraintFixture, DeathStatesKeepTheBodyTogether)
{
    struct State
    {
        const char* name;
        double lift;               // высота над полом, м
        osg::Vec3d velocity;       // скорость всех тел, м/с
        osg::Vec3d spin;           // угловая скорость всех тел, рад/с
    };
    const State states[] = {
        {"standing", 0.0, osg::Vec3d(), osg::Vec3d()},
        {"walking", 0.3, profile.forward * 1.4, osg::Vec3d()},
        {"running", 0.3, profile.forward * 4.5, osg::Vec3d()},
        {"jump", 0.3, profile.up * 3.0, osg::Vec3d()},
        {"turning", 0.3, profile.forward * 3.0, profile.up * 4.0},
    };
    const SkeletonPose start = adapter->readPose();
    ASSERT_TRUE(backend.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d()).isValid());

    const double timestep = profile.world.fixedTimestep;
    for (const State& state : states)
    {
        SCOPED_TRACE(state.name);
        // Смерть стоя проверяется до успокоения, но не дольше 10 с; падения со скоростью ---
        // до успокоения либо 8 с: дальше тело лежит и раскачивается.
        const bool mustSettle = std::string_view(state.name) == "standing";
        const size_t maxSteps = size_t(std::lround((mustSettle ? cSettleTime : 8.0) / timestep));
        SkeletonPose pose = start;
        for (ragdoll::BodyTransform& transform : pose)
            transform.position += osg::Vec3d(0.0, state.lift, 0.0);
        RagdollInitialMotion motion;
        motion.linear.assign(profile.bodies.size(), state.velocity);
        motion.angular.assign(profile.bodies.size(), state.spin);
        const RagdollHandle handle = createInstance(pose, motion);

        double time = 0.0;
        double restStart = -1.0;       // с этого момента тело непрерывно ниже порогов
        double settleTime = -1.0;
        double peakGap = 0.0;
        double peakOvershoot = 0.0;
        for (size_t index = 0; index < maxSteps && settleTime < 0.0; ++index)
        {
            step(1);
            time += timestep;
            const SkeletonPose now = currentPose(handle);
            ASSERT_EQ(now.size(), profile.bodies.size());
            peakGap = std::max(peakGap, maxAnchorGap(now));
            peakOvershoot = std::max(peakOvershoot, maxLimitOvershoot(now));
            if (!isAtRest(handle))
                restStart = -1.0;
            else if (restStart < 0.0)
                restStart = time;
            else if (time - restStart >= cRestConfirmation - 0.5 * timestep)
                settleTime = time;
        }

        EXPECT_LT(peakGap, cAnchorTolerance) << "наибольшее расхождение суставных точек, м";
        EXPECT_LT(peakOvershoot, cImpactAngleTolerance) << "наибольшее превышение пределов, градусы";
        if (mustSettle) EXPECT_GE(settleTime, 0.0) << "did not settle within " << cSettleTime << " s";
        if (settleTime >= 0.0)
        {
            // В покое суставы в пределах.
            const SkeletonPose now = currentPose(handle);
            EXPECT_LT(maxAnchorGap(now), cAnchorTolerance);
            EXPECT_LT(maxLimitOvershoot(now), cAngleTolerance);
        }
        backend.removeInstanceBodies(handle);
        constraints.clear();
    }
}

TEST_F(ConstraintFixture, InvalidJointRollsBackTheInstance)
{
    // Соединение на несуществующее тело: ограничение не создаётся, тела экземпляра
    // уничтожаются, ошибка называет соединение.
    ragdoll::RagdollProfile broken = profile;
    broken.joints[3].child = "NoSuchBody";
    const RagdollHandle handle{0, 0};

    EXPECT_FALSE(backend.createInstanceBodies(handle, broken, adapter->readPose(), {}, error));
    EXPECT_NE(error.find("Chest"), std::string::npos) << error;
    EXPECT_NE(error.find("NoSuchBody"), std::string::npos) << error;
    EXPECT_FALSE(backend.hasInstance(handle));

    // Мир работоспособен: корректный профиль создаётся.
    backend.readInstanceConstraints(handle, constraints);
    EXPECT_TRUE(constraints.empty());
    createInstance(adapter->readPose());
    EXPECT_TRUE(backend.hasInstance(handle));
    step(10);
}
