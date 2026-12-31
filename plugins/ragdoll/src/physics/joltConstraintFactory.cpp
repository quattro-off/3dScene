#include "joltPhysicsBackend.h"

#include "joltMath.h"

#include <osg/mathCompat.h>
#include "ragdoll/poseConverter.h"

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>

#include <cmath>
#include <numbers>

namespace ragdoll
{
    namespace
    {
        // Углы профиля заданы в градусах, Jolt принимает радианы (§ 12.3).
        constexpr double kRadiansPerDegree = std::numbers::pi / 180.0;
        // Оси считаются перпендикулярными, если косинус угла между ними меньше этой
        // величины (оси строятся векторным произведением, погрешность --- округление).
        constexpr double kPerpendicularTolerance = 1.0e-4;

        bool fail(std::string& error, const std::string& message)
        {
            error = message;
            return false;
        }

        // Единичный кватернион; нулевой или нечисловой остаётся тождественным.
        osg::Quatd unit(const osg::Quatd& q)
        {
            if (!osg::isValid(q) || !(q.length() > 1.0e-12)) return osg::Quatd();
            osg::Quatd result = q;
            osg::normalize(result);
            return result;
        }

        // Ось считается определённой: конечна и единичная с точностью до 0,5.
        bool defined(const osg::Vec3d& axis)
        {
            return osg::isFinite(axis) && axis.length2() > 0.5;
        }

        // Скалярное произведение осей после нормализации (загрузчик профиля выдаёт
        // единичные оси; нормализация страхует от накопленной погрешности).
        double cosineBetween(osg::Vec3d a, osg::Vec3d b)
        {
            if (!defined(a) || !defined(b)) return 2.0;
            static_cast<void>(a.normalize());
            static_cast<void>(b.normalize());
            return a * b;
        }

        bool perpendicular(const osg::Vec3d& a, const osg::Vec3d& b)
        {
            return std::abs(cosineBetween(a, b)) < kPerpendicularTolerance;
        }

        float radians(double degrees)
        {
            return float(degrees * kRadiansPerDegree);
        }

        bool finiteLimits(const JointSettings& joint)
        {
            const double values[] = {joint.flexionMin, joint.flexionMax, joint.lateralMin, joint.lateralMax,
                                     joint.twistMin, joint.twistMax, joint.hingeMin, joint.hingeMax,
                                     joint.swingHalfAngle};
            for (const double value : values)
                if (!std::isfinite(value)) return false;
            return true;
        }

        // Повороты тел от bind pose к позе создания --- мировые повороты, переводящие
        // рамку тела из ориентации bind в ориентацию now. В записи osgMath произведение
        // применяется слева направо (сначала левый сомножитель), поэтому поворот
        // «сначала inverse(bind), затем now» записывается как bind^-1 * now.
        struct BodyRotations
        {
            osg::Quatd parent;
            osg::Quatd child;
        };

        BodyRotations rotationsFromBind(const SkeletonPose& pose, const RagdollProfile& profile,
                                        size_t parent, size_t child)
        {
            const auto sinceBind = [](const BodyTransform& now, const BodyTransform& bind)
            {
                return unit(bind.orientation.conj() * now.orientation);
            };
            return {sinceBind(pose[parent], profile.bindPose[parent]),
                    sinceBind(pose[child], profile.bindPose[child])};
        }

        // Ось bind pose, повёрнутая в текущее положение тела.
        osg::Vec3d carried(const osg::Vec3d& axis, const osg::Quatd& rotation)
        {
            return rotation * axis;
        }

        // Ограниченное 3D-вращение (§ 12.3): SixDOFConstraint, поступательные степени
        // закреплены, вращательные ограничены. Ось X рамки --- скручивание (вдоль
        // сегмента), Y --- сгибание, Z = X × Y --- отведение. Рамка правая, поэтому
        // сторона оси Z, соответствующая положительному отведению, задаётся знаком
        // lateralSign: при отрицательном знаке пределы меняются местами и знак.
        JPH::Ref<JPH::Constraint> createSixDof(const JointSettings& joint, const JointFrame& frame,
                                               const BodyRotations& rotations, const osg::Vec3d& point,
                                               JPH::Body& parent, JPH::Body& child)
        {
            JPH::SixDOFConstraintSettings settings;
            settings.mSpace = JPH::EConstraintSpace::WorldSpace;
            settings.mPosition1 = settings.mPosition2 = toJolt(point);
            settings.mAxisX1 = toJoltDirection(carried(frame.twistAxis, rotations.parent));
            settings.mAxisY1 = toJoltDirection(carried(frame.flexionAxis, rotations.parent));
            settings.mAxisX2 = toJoltDirection(carried(frame.twistAxis, rotations.child));
            settings.mAxisY2 = toJoltDirection(carried(frame.flexionAxis, rotations.child));
            // Пределы сгибания и отведения несимметричны относительно нуля.
            settings.mSwingType = JPH::ESwingType::Pyramid;

            using EAxis = JPH::SixDOFConstraintSettings::EAxis;
            settings.MakeFixedAxis(EAxis::TranslationX);
            settings.MakeFixedAxis(EAxis::TranslationY);
            settings.MakeFixedAxis(EAxis::TranslationZ);
            settings.SetLimitedAxis(EAxis::RotationX, radians(joint.twistMin), radians(joint.twistMax));
            settings.SetLimitedAxis(EAxis::RotationY, radians(joint.flexionMin), radians(joint.flexionMax));

            // Положительный угол вокруг оси Z поворачивает сегмент (ось X) к оси Y; ось
            // отведения смотрит в сторону lateralSign, поэтому при знаке −1 пределы
            // инвертируются вместе с осью.
            if (frame.lateralSign > 0)
                settings.SetLimitedAxis(EAxis::RotationZ, radians(joint.lateralMin), radians(joint.lateralMax));
            else
                settings.SetLimitedAxis(EAxis::RotationZ, radians(-joint.lateralMax), radians(-joint.lateralMin));

            return settings.Create(parent, child);
        }

        // Шарнир (§ 12.3): ось --- по направлению родительского сегмента (bend), нормаль
        // рамки --- сам родительский сегмент, перпендикулярный оси. Пределы содержат
        // нуль (проверяет загрузчик профиля).
        JPH::Ref<JPH::Constraint> createHinge(const JointSettings& joint, const osg::Vec3d& parentSegment,
                                              const BodyRotations& rotations, const osg::Vec3d& point,
                                              JPH::Body& parent, JPH::Body& child)
        {
            JPH::HingeConstraintSettings settings;
            settings.mSpace = JPH::EConstraintSpace::WorldSpace;
            settings.mPoint1 = settings.mPoint2 = toJolt(point);
            settings.mHingeAxis1 = toJoltDirection(carried(joint.flexionAxis, rotations.parent));
            settings.mNormalAxis1 = toJoltDirection(carried(parentSegment, rotations.parent));
            settings.mHingeAxis2 = toJoltDirection(carried(joint.flexionAxis, rotations.child));
            settings.mNormalAxis2 = toJoltDirection(carried(parentSegment, rotations.child));
            settings.mLimitsMin = radians(joint.hingeMin);
            settings.mLimitsMax = radians(joint.hingeMax);
            return settings.Create(parent, child);
        }

        // Swing-Twist (§ 12.3): симметричный конус качания вокруг сегмента и предел
        // скручивания. Ось плоскости --- ось сгибания, перпендикулярная сегменту.
        JPH::Ref<JPH::Constraint> createSwingTwist(const JointSettings& joint, const BodyRotations& rotations,
                                                   const osg::Vec3d& point, JPH::Body& parent, JPH::Body& child)
        {
            JPH::SwingTwistConstraintSettings settings;
            settings.mSpace = JPH::EConstraintSpace::WorldSpace;
            settings.mPosition1 = settings.mPosition2 = toJolt(point);
            settings.mTwistAxis1 = toJoltDirection(carried(joint.segment, rotations.parent));
            settings.mPlaneAxis1 = toJoltDirection(carried(joint.flexionAxis, rotations.parent));
            settings.mTwistAxis2 = toJoltDirection(carried(joint.segment, rotations.child));
            settings.mPlaneAxis2 = toJoltDirection(carried(joint.flexionAxis, rotations.child));
            settings.mSwingType = JPH::ESwingType::Cone;
            settings.mNormalHalfConeAngle = radians(joint.swingHalfAngle);
            settings.mPlaneHalfConeAngle = radians(joint.swingHalfAngle);
            settings.mTwistMinAngle = radians(joint.twistMin);
            settings.mTwistMaxAngle = radians(joint.twistMax);
            return settings.Create(parent, child);
        }
    }

    // Рамки всех ограничений строятся по одним и тем же осям bind pose, перенесённым
    // в текущее положение каждого из соединяемых тел (§ 10.7, § 12.3). Ограничение
    // измеряет поворот дочернего тела относительно родителя с момента bind pose, поэтому
    // нулевые углы соответствуют bind pose независимо от позы, в которой создан экземпляр.
    bool JoltConstraintFactory::create(JPH::PhysicsSystem& physicsSystem, const RagdollProfile& profile,
                                       const std::vector<JPH::BodyID>& bodies, const SkeletonPose& pose,
                                       std::vector<JPH::Ref<JPH::Constraint>>& constraints, std::string& error)
    {
        constraints.clear();
        const size_t count = profile.bodies.size();
        if (bodies.size() != count || pose.size() != count)
            return fail(error, "the profile, the bodies and the pose must describe the same bodies");
        if (profile.joints.empty()) return true;       // соединений нет --- ограничений нет
        if (profile.bindPose.size() != count)
            return fail(error, "the profile has no bind pose of its bodies: the joint frames cannot be built");

        const JPH::BodyLockInterface& locks = physicsSystem.GetBodyLockInterface();
        for (const JointSettings& joint : profile.joints)
        {
            const std::string context = "joint '" + joint.parent + "' -> '" + joint.child + "'";
            const auto rollback = [&](const std::string& message)
            {
                // Созданные ограничения ещё не в системе: освобождаются ссылки на них.
                constraints.clear();
                return fail(error, context + ": " + message);
            };

            const size_t parent = profile.bodyIndex(joint.parent);
            const size_t child = profile.bodyIndex(joint.child);
            if (parent == RagdollProfile::npos || child == RagdollProfile::npos || parent == child)
                return rollback("parent and child must be two different body ids");
            if (bodies[parent].IsInvalid() || bodies[child].IsInvalid())
                return rollback("a body of the joint is not created");
            if (!finiteLimits(joint))
                return rollback("the limits are not finite numbers");
            if (joint.type == JointType::SixDof &&
                (joint.flexionMin > joint.flexionMax || joint.lateralMin > joint.lateralMax ||
                 joint.twistMin > joint.twistMax))
                return rollback("the limits of an axis must be ordered (min <= max)");
            if (joint.type == JointType::Hinge && joint.hingeMin > joint.hingeMax)
                return rollback("the hinge limits must be ordered (min <= max)");
            if (joint.type == JointType::SwingTwist && joint.twistMin > joint.twistMax)
                return rollback("the twist limits must be ordered (min <= max)");

            // Суставная точка --- сустав управляющей кости дочернего тела (§ 9.3).
            const osg::Vec3d point = pose[child].position;

            JPH::Ref<JPH::Constraint> constraint;
            {
                // Тела блокируются только на время создания ограничения.
                const JPH::BodyID jointBodies[2] = {bodies[parent], bodies[child]};
                JPH::BodyLockMultiWrite lock(locks, jointBodies, 2);
                JPH::Body* parentBody = lock.GetBody(0);
                JPH::Body* childBody = lock.GetBody(1);
                if (parentBody == nullptr || childBody == nullptr)
                    return rollback("a body of the joint is not in the physics system");

                switch (joint.type)
                {
                case JointType::SixDof:
                {
                    JointFrame frame;
                    const AnatomicalAxes axes{joint.segment, joint.flexionAxis, joint.lateralAxis};
                    if (!PoseConverter::jointFrame(axes, frame))
                        return rollback("the lateral axis is not orthogonal to the flexion axis: "
                                        "the joint frame is undefined for the segment direction");
                    constraint = createSixDof(joint, frame, rotationsFromBind(pose, profile, parent, child),
                                              point, *parentBody, *childBody);
                    break;
                }
                case JointType::Hinge:
                {
                    const osg::Vec3d& parentSegment = profile.bodies[parent].segment;
                    if (!defined(joint.flexionAxis) || !defined(parentSegment) ||
                        !perpendicular(joint.flexionAxis, parentSegment))
                        return rollback("the hinge axis is undefined or not perpendicular to the parent segment");
                    constraint = createHinge(joint, parentSegment, rotationsFromBind(pose, profile, parent, child),
                                             point, *parentBody, *childBody);
                    break;
                }
                case JointType::SwingTwist:
                default:
                    if (!defined(joint.segment) || !defined(joint.flexionAxis) ||
                        !perpendicular(joint.segment, joint.flexionAxis))
                        return rollback("the twist axis is undefined or not perpendicular to the flexion axis");
                    constraint = createSwingTwist(joint, rotationsFromBind(pose, profile, parent, child), point,
                                                  *parentBody, *childBody);
                    break;
                }
            }
            constraints.push_back(constraint);
        }

        // Ограничения добавляются в систему после снятия блокировок тел: порядок
        // блокировок Jolt --- сначала список ограничений системы, затем тела
        // (PhysicsLock.h); обратный порядок останавливал бы Debug-сборку утверждением.
        for (const JPH::Ref<JPH::Constraint>& constraint : constraints)
            physicsSystem.AddConstraint(constraint);
        return true;
    }
} // namespace ragdoll
