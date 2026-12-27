#include "testUtils.h"

#include <gtest/gtest.h>

#include "physics/joltPhysicsBackend.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

// Unit-тесты физического ядра (спецификация § 21.1): создание тел из профиля,
// статические примитивы, шаг симуляции и чтение состояния через JoltPhysicsBackend.
// Допуски --- ТЗ § 12: положения 1 мм, ориентации 0,1° (п. 2); относительные 1 %
// для скоростей (п. 3, 4) и свободного падения (п. 5); проникновение до 2 см (п. 8).

namespace
{
    using ragdoll::JoltPhysicsBackend;
    using ragdoll::RagdollHandle;
    using ragdoll::RagdollInitialMotion;
    using ragdoll::SkeletonPose;
    using ragdoll::StaticBodyHandle;

    constexpr double cGravity = 9.81;
    constexpr double cStep = 1.0 / 60.0;
    constexpr double cPositionTolerance = 1.0e-3;              // 1 мм
    constexpr double cRotationTolerance = 0.1 * std::numbers::pi / 180.0;   // 0,1°
    constexpr double cRelativeTolerance = 0.01;                // 1 %
    constexpr double cPenetrationTolerance = 0.02;              // 2 см

    // Две позы одного размера совпадают в пределах допусков.
    void expectSamePose(const SkeletonPose& actual, const SkeletonPose& expected, double positionTolerance,
                        double rotationTolerance)
    {
        ASSERT_EQ(actual.size(), expected.size());
        for (size_t i = 0; i < expected.size(); ++i)
        {
            SCOPED_TRACE("body " + std::to_string(i));
            EXPECT_LE((actual[i].position - expected[i].position).length(), positionTolerance);
            EXPECT_LE(test::rotationBetween(actual[i].orientation, expected[i].orientation), rotationTolerance);
        }
    }

    // Скорости, задающие единое движение всей модели: поступательное со скоростью
    // linear и вращение с угловой скоростью angular вокруг точки pivot.
    // linear --- скорости центров масс. Скобки обязательны: в C++ сложение старше
    // исключающего ИЛИ, поэтому без них выражение читалось бы как (linear + angular) ^ r.
    RagdollInitialMotion rigidMotion(const ragdoll::RagdollProfile& profile, const SkeletonPose& pose,
                                     const osg::Vec3d& linear, const osg::Vec3d& angular,
                                     const osg::Vec3d& pivot)
    {
        RagdollInitialMotion motion;
        for (size_t i = 0; i < pose.size(); ++i)
        {
            const osg::Vec3d center = pose[i].position + pose[i].orientation * profile.bodies[i].centerOfMass;
            motion.linear.push_back(linear + (angular ^ (center - pivot)));
            motion.angular.push_back(angular);
        }
        return motion;
    }

    class PhysicsBackendFixture : public TypeVFixture
    {
    protected:
        void SetUp() override
        {
            TypeVFixture::SetUp();
            ASSERT_TRUE(backend.create(JoltPhysicsBackend::WorldParameters{}, error)) << error;
        }

        // Тела экземпляра в позе pose с профилем typeV_human.xml.
        RagdollHandle createInstance(const SkeletonPose& pose, const RagdollInitialMotion& motion = {})
        {
            const RagdollHandle handle{3, 7};
            EXPECT_TRUE(backend.createInstanceBodies(handle, profile, pose, motion, error)) << error;
            return handle;
        }

        // Поднимает скелет целиком: сдвиг корня не меняет позу относительно корня.
        void liftSkeleton(double height)
        {
            skeleton.world_root_position += osg::Vec3d(0.0, height, 0.0);
        }

        void step(size_t count, double timestep = cStep, int substeps = 2)
        {
            for (size_t i = 0; i < count; ++i) ASSERT_TRUE(backend.step(timestep, substeps));
        }

        JoltPhysicsBackend backend;
    };

    // Профиль из одного тела --- сферы головы: столкновение отдельного тела
    // с примитивами окружения.
    class SphereBackendFixture : public PhysicsBackendFixture
    {
    protected:
        void SetUp() override
        {
            PhysicsBackendFixture::SetUp();
            sphereProfile.forward = profile.forward;
            sphereProfile.up = profile.up;
            sphereProfile.bodies.push_back(profile.bodies[profile.bodyIndex("Head")]);
            radius = sphereProfile.bodies[0].collider.radius;
        }

        // Сфера опускается с высоты dropY над точкой (x; z): центр сферы --- на dropY.
        RagdollHandle dropSphere(uint32_t index, double x, double z, double dropY)
        {
            const SkeletonPose pose{ragdoll::BodyTransform{osg::Vec3d(x, dropY - radius, z), osg::Quatd()}};
            const RagdollHandle handle{index, 0};
            EXPECT_TRUE(backend.createInstanceBodies(handle, sphereProfile, pose, {}, error)) << error;
            return handle;
        }

        // Мировой центр сферы тела.
        osg::Vec3d sphereCenter(RagdollHandle handle)
        {
            std::vector<osg::Vec3d> centers;
            backend.readInstanceCentersOfMass(handle, centers);
            EXPECT_EQ(centers.size(), 1u);
            return centers.empty() ? osg::Vec3d() : centers[0];
        }

        ragdoll::RagdollProfile sphereProfile;
        double radius = 0.0;
    };
}

TEST(JoltPhysicsBackend, WorldsCoexistAndAreRecreated)
{
    // Спецификация § 12.2: Jolt инициализируется при создании первого backend
    // в процессе и завершается после уничтожения последнего.
    JoltPhysicsBackend first;
    JoltPhysicsBackend second;
    std::string error;

    // Недопустимые границы мира отклоняются и не оставляют частично созданного мира.
    JoltPhysicsBackend::WorldParameters invalid;
    invalid.maxRigidBodies = 0;
    EXPECT_FALSE(first.create(invalid, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(first.isCreated());

    // Число итераций решателя --- положительное.
    JoltPhysicsBackend::WorldParameters noVelocityIterations;
    noVelocityIterations.velocityIterations = 0;
    EXPECT_FALSE(first.create(noVelocityIterations, error));
    EXPECT_NE(error.find("iterations"), std::string::npos) << error;
    EXPECT_FALSE(first.isCreated());
    JoltPhysicsBackend::WorldParameters noPositionIterations;
    noPositionIterations.positionIterations = -1;
    EXPECT_FALSE(first.create(noPositionIterations, error));
    EXPECT_FALSE(first.isCreated());

    ASSERT_TRUE(first.create(JoltPhysicsBackend::WorldParameters{}, error)) << error;
    ASSERT_TRUE(second.create(JoltPhysicsBackend::WorldParameters{}, error)) << error;
    EXPECT_TRUE(first.isCreated());
    EXPECT_TRUE(second.isCreated());

    first.destroy();
    EXPECT_FALSE(first.isCreated());
    EXPECT_TRUE(second.isCreated());

    ASSERT_TRUE(first.create(JoltPhysicsBackend::WorldParameters{}, error)) << error;
    EXPECT_TRUE(first.isCreated());
}

TEST_F(PhysicsBackendFixture, BodiesReproduceThePoseAtSwitch)
{
    // ТЗ § 12, п. 2: тела создаются точно в позе источника.
    const SkeletonPose pose = adapter->readPose();
    const RagdollHandle handle = createInstance(pose);
    EXPECT_TRUE(backend.hasInstance(handle));

    SkeletonPose created;
    backend.readInstancePose(handle, created);
    expectSamePose(created, pose, cPositionTolerance, cRotationTolerance);

    // Скорости не заданы --- нулевые.
    ragdoll::SkeletonMotion motion;
    backend.readInstanceMotion(handle, motion);
    ASSERT_EQ(motion.linear.size(), pose.size());
    ASSERT_EQ(motion.angular.size(), pose.size());
    for (size_t i = 0; i < pose.size(); ++i)
    {
        EXPECT_LT(motion.linear[i].length(), 1.0e-6) << i;
        EXPECT_LT(motion.angular[i].length(), 1.0e-6) << i;
    }
}

TEST_F(PhysicsBackendFixture, FreeFallFollowsGravityFormula)
{
    // ТЗ § 12, п. 5: без контактов падение описывается s = g*t^2/2 с погрешностью до 1 %.
    // Скелет поднят на 6 м, статических тел нет.
    liftSkeleton(6.0);
    const SkeletonPose start = adapter->readPose();
    const RagdollHandle handle = createInstance(start);
    const int substeps = profile.world.substeps;
    const double substep = cStep / substeps;
    const double damping = profile.bodies[0].linearDamping;

    std::vector<osg::Vec3d> startCenters;
    backend.readInstanceCentersOfMass(handle, startCenters);
    ASSERT_EQ(startCenters.size(), start.size());

    // Дискретная схема (test::freeFallDistance) опережает параболу на 1/n (n --- число
    // подшагов): за 0,25 с это 3,3 %. Поэтому промежуточные моменты сверяются с точным
    // путём схемы (с поправкой на демпфирование), а строгая проверка по формуле --- за 1 с.
    const double moments[] = {0.25, 0.5, 0.75, 1.0};
    size_t stepsDone = 0;
    for (const double time : moments)
    {
        const size_t target = size_t(std::lround(time / cStep));
        SCOPED_TRACE("t = " + std::to_string(time) + " s");
        step(target - stepsDone, cStep, substeps);
        stepsDone = target;

        const double discrete = test::freeFallDistance(cGravity, stepsDone * substeps, substep);
        const double tolerance = discrete * test::freeFallTolerance(damping, time);

        std::vector<osg::Vec3d> centers;
        backend.readInstanceCentersOfMass(handle, centers);
        SkeletonPose pose;
        backend.readInstancePose(handle, pose);
        for (size_t i = 0; i < centers.size(); ++i)
        {
            SCOPED_TRACE(profile.bodies[i].id);
            const osg::Vec3d displacement = centers[i] - startCenters[i];

            // Падение --- по вертикали; вбок тела не смещаются.
            EXPECT_LT(std::abs(displacement[0]), cPositionTolerance);
            EXPECT_LT(std::abs(displacement[2]), cPositionTolerance);
            EXPECT_NEAR(-displacement[1], discrete, tolerance);

            // Без вращения ориентации рамок тел не меняются.
            EXPECT_LT(test::rotationBetween(pose[i].orientation, start[i].orientation), cRotationTolerance);
        }
    }

    // Строгая проверка ТЗ: за 1 с путь отличается от g*t^2/2 не более чем на 1 %.
    std::vector<osg::Vec3d> centers;
    backend.readInstanceCentersOfMass(handle, centers);
    const double expected = 0.5 * cGravity;
    for (size_t i = 0; i < centers.size(); ++i)
        EXPECT_NEAR(startCenters[i][1] - centers[i][1], expected, cRelativeTolerance * expected)
            << profile.bodies[i].id;
}

TEST_F(PhysicsBackendFixture, VelocitiesArePassedToBodies)
{
    // ТЗ § 12, п. 3, 4: в момент переключения тела получают заданные скорости ---
    // поступательные и угловые. Движение всей модели единое (поступательное плюс
    // вращение вокруг общей оси), поэтому оно корректно и при суставных ограничениях.
    liftSkeleton(6.0);
    const SkeletonPose start = adapter->readPose();
    const osg::Vec3d linear(1.5, -0.75, 0.3);
    const osg::Vec3d angular(0.03, 0.245, -0.05);
    const osg::Vec3d pivot(0.0, 6.9, 0.0);
    const RagdollInitialMotion motion = rigidMotion(profile, start, linear, angular, pivot);
    const RagdollHandle handle = createInstance(start, motion);

    // Скорости сразу после создания --- с относительной погрешностью до 1 %.
    ragdoll::SkeletonMotion read;
    backend.readInstanceMotion(handle, read);
    ASSERT_EQ(read.linear.size(), motion.linear.size());
    ASSERT_EQ(read.angular.size(), motion.angular.size());
    for (size_t i = 0; i < read.linear.size(); ++i)
    {
        SCOPED_TRACE(profile.bodies[i].id);
        EXPECT_LE((read.linear[i] - motion.linear[i]).length(), cRelativeTolerance * motion.linear[i].length());
        EXPECT_LE((read.angular[i] - motion.angular[i]).length(), cRelativeTolerance * motion.angular[i].length());
    }

    // За шаг физики центр масс проходит путь v*t (плюс гравитация), а рамка
    // поворачивается на угол w*t: расхождение --- до 1 %. Скорость вращения мала
    // (около 14 градусов в секунду): решатель линеаризует движение за шаг и правит
    // суставы на величину порядка w*d/r (d --- плечо сустава, r --- плечо центра
    // масс), при быстром вращении у лёгких сегментов рук поправка превышает 1 %.
    std::vector<osg::Vec3d> startCenters;
    backend.readInstanceCentersOfMass(handle, startCenters);
    step(1);

    std::vector<osg::Vec3d> centers;
    backend.readInstanceCentersOfMass(handle, centers);
    SkeletonPose pose;
    backend.readInstancePose(handle, pose);
    const double speed = angular.length();
    const osg::Quatd rotation(speed * cStep, angular / speed);     // мировой поворот за шаг
    for (size_t i = 0; i < centers.size(); ++i)
    {
        SCOPED_TRACE(profile.bodies[i].id);

        // Центр масс за шаг: свободное движение плюс падение за шаг в дискретности движка.
        const osg::Vec3d expected = motion.linear[i] * cStep +
                                    osg::Vec3d(0.0, -test::freeFallDistance(cGravity, 2, 0.5 * cStep), 0.0);
        const osg::Vec3d actual = centers[i] - startCenters[i];
        EXPECT_LE((actual - expected).length(), cRelativeTolerance * expected.length());

        // Мировой поворот в записи osgMath стоит справа: сначала прежняя ориентация.
        const osg::Quatd expectedOrientation = start[i].orientation * rotation;
        EXPECT_LE(test::rotationBetween(pose[i].orientation, expectedOrientation),
                  cRelativeTolerance * speed * cStep);
    }
}

TEST_F(PhysicsBackendFixture, InstancesFallIndependently)
{
    // Три экземпляра одного профиля в одном мире: формы и фильтр общие, тела разные.
    liftSkeleton(6.0);
    const SkeletonPose pose = adapter->readPose();
    for (uint32_t i = 0; i < 3; ++i)
    {
        SkeletonPose shifted = pose;
        for (ragdoll::BodyTransform& body : shifted) body.position += osg::Vec3d(2.0 * i, 0.0, 0.0);
        const RagdollHandle handle{i, 1};
        ASSERT_TRUE(backend.createInstanceBodies(handle, profile, shifted, {}, error)) << error;
    }

    step(60);       // 1 с

    const double substep = cStep / profile.world.substeps;
    const double expected = test::freeFallDistance(cGravity, 60u * profile.world.substeps, substep);
    const double tolerance = expected * test::freeFallTolerance(profile.bodies[0].linearDamping, 1.0);
    for (uint32_t i = 0; i < 3; ++i)
    {
        SCOPED_TRACE("instance " + std::to_string(i));
        const RagdollHandle handle{i, 1};
        SkeletonPose now;
        backend.readInstancePose(handle, now);
        ASSERT_EQ(now.size(), pose.size());
        for (size_t body = 0; body < now.size(); ++body)
        {
            // Каждое тело упало как свободное и осталось на своём месте относительно других.
            const osg::Vec3d moved = now[body].position - pose[body].position - osg::Vec3d(2.0 * i, 0.0, 0.0);
            EXPECT_NEAR(-moved[1], expected, tolerance) << profile.bodies[body].id;
            EXPECT_LT(test::rotationBetween(now[body].orientation, pose[body].orientation), cRotationTolerance);
        }
    }
}

TEST_F(PhysicsBackendFixture, BodiesFallOntoStaticPlane)
{
    // ТЗ § 12, п. 6: тела падают на неподвижную плоскость и не проходят сквозь неё.
    // События контактов экземпляра считаются. Покой проверяется в тестах менеджера с
    // суставными ограничениями: отдельные сферы и капсулы катятся по плоскости.
    liftSkeleton(0.3);
    ASSERT_TRUE(backend.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d(0.0, 0.0, 0.0)).isValid());

    const RagdollHandle handle = createInstance(adapter->readPose());
    EXPECT_EQ(backend.instanceContactEvents(handle), 0u);

    step(180);      // 3 с

    std::vector<osg::Vec3d> centers;
    backend.readInstanceCentersOfMass(handle, centers);
    ASSERT_EQ(centers.size(), profile.bodies.size());
    for (size_t i = 0; i < centers.size(); ++i)
    {
        SCOPED_TRACE(profile.bodies[i].id);
        // Коллайдеры лежат на плоскости Y = 0: центры масс --- выше неё.
        EXPECT_GT(centers[i][1], 0.0);
    }
    EXPECT_GT(backend.instanceContactEvents(handle), 0u);
    EXPECT_GT(backend.lastStepSeconds(), 0.0);
}

TEST_F(PhysicsBackendFixture, StaticPrimitivesAreRegisteredAndReleased)
{
    // Спецификация § 13.1, § 13.4: Plane, Box, Sphere, Capsule; удаление тела делает
    // его handle недействительным.
    const osg::Vec3d zero(0.0, 0.0, 0.0);
    const osg::Quatd identity;

    const StaticBodyHandle plane = backend.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), zero);
    const StaticBodyHandle box = backend.addStaticBox(osg::Vec3d(2.0, 0.5, 0.0), identity,
                                                       osg::Vec3d(0.5, 0.5, 0.5));
    const StaticBodyHandle sphere = backend.addStaticSphere(osg::Vec3d(-2.0, 0.5, 0.0), 0.5);
    const StaticBodyHandle capsule = backend.addStaticCapsule(osg::Vec3d(0.0, 0.5, -2.0), identity, 0.5, 0.2);
    EXPECT_TRUE(plane.isValid());
    EXPECT_TRUE(box.isValid());
    EXPECT_TRUE(sphere.isValid());
    EXPECT_TRUE(capsule.isValid());
    EXPECT_TRUE(backend.hasStaticBody(plane));
    EXPECT_TRUE(backend.hasStaticBody(box));
    EXPECT_TRUE(backend.hasStaticBody(sphere));
    EXPECT_TRUE(backend.hasStaticBody(capsule));
    EXPECT_EQ(capsule.index, plane.index + 3);

    // Недопустимые параметры отклоняются и слота не занимают.
    EXPECT_FALSE(backend.addStaticBox(zero, identity, osg::Vec3d(0.5, 0.0, 0.5)).isValid());
    EXPECT_FALSE(backend.addStaticSphere(zero, 0.0).isValid());
    EXPECT_FALSE(backend.addStaticCapsule(zero, identity, -1.0, 0.2).isValid());
    EXPECT_FALSE(backend.addStaticPlane(zero, zero).isValid());
    EXPECT_FALSE(backend.addStaticBox(zero, identity, zero).isValid());
    EXPECT_FALSE(backend.hasStaticBody(StaticBodyHandle{capsule.index + 1, 0}));

    backend.removeStaticBody(box);
    EXPECT_FALSE(backend.hasStaticBody(box));
    EXPECT_TRUE(backend.hasStaticBody(plane));

    // Слот удалённого тела занимает новое тело; прежний handle не действует.
    const StaticBodyHandle reused = backend.addStaticSphere(osg::Vec3d(0.0, 3.0, 0.0), 0.25);
    EXPECT_TRUE(reused.isValid());
    EXPECT_EQ(reused.index, box.index);
    EXPECT_NE(reused.generation, box.generation);
    EXPECT_TRUE(backend.hasStaticBody(reused));
    EXPECT_FALSE(backend.hasStaticBody(box));

    // Удаление по устаревшему handle не трогает новое тело.
    backend.removeStaticBody(box);
    EXPECT_TRUE(backend.hasStaticBody(reused));

    backend.removeAllStaticBodies();
    EXPECT_FALSE(backend.hasStaticBody(reused));
    EXPECT_FALSE(backend.hasStaticBody(plane));
    EXPECT_FALSE(backend.hasStaticBody(sphere));
    EXPECT_FALSE(backend.hasStaticBody(capsule));
}

TEST_F(SphereBackendFixture, SphereDoesNotPenetratePrimitives)
{
    // Спецификация § 21.2, п. 7 и ТЗ § 12, п. 8: сфера падает на плоскость, коробку,
    // сферу и капсулу; контакт возникает, проникновение в примитив --- не более 2 см.
    const double dropY = 2.5;
    ASSERT_TRUE(backend.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d(0.0, 0.0, 0.0)).isValid());

    const osg::Vec3d boxCenter(0.0, 0.5, 0.0);
    const osg::Vec3d boxHalf(0.5, 0.5, 0.5);
    ASSERT_TRUE(backend.addStaticBox(boxCenter, osg::Quatd(), boxHalf).isValid());

    const osg::Vec3d sphereStatic(3.0, 0.5, 0.0);
    const double staticRadius = 0.5;
    ASSERT_TRUE(backend.addStaticSphere(sphereStatic, staticRadius).isValid());

    // Капсула: ось повёрнута с Y на X; цилиндр --- от x = 5,5 до x = 6,5 на высоте 0,2.
    const osg::Vec3d capsuleCenter(6.0, 0.2, 0.0);
    const double halfHeight = 0.5;
    const double capsuleRadius = 0.2;
    ASSERT_TRUE(backend.addStaticCapsule(capsuleCenter,
                                         osg::Quatd(0.5 * std::numbers::pi, osg::Vec3d(0.0, 0.0, 1.0)),
                                         halfHeight, capsuleRadius).isValid());

    const RagdollHandle onPlane = dropSphere(0, -3.0, 0.0, dropY);
    const RagdollHandle onBox = dropSphere(1, boxCenter[0], boxCenter[2], dropY);
    const RagdollHandle onSphere = dropSphere(2, sphereStatic[0], sphereStatic[2], dropY);
    const RagdollHandle onCapsule = dropSphere(3, capsuleCenter[0], capsuleCenter[2], dropY);

    step(180);      // 3 с

    for (const RagdollHandle handle : {onPlane, onBox, onSphere, onCapsule})
    {
        SCOPED_TRACE("instance " + std::to_string(handle.index));
        EXPECT_GT(backend.instanceContactEvents(handle), 0u);
    }

    // Плоскость Y = 0.
    EXPECT_GE(sphereCenter(onPlane)[1], radius - cPenetrationTolerance);

    // Коробка: расстояние от центра сферы до ближайшей точки коробки.
    {
        const osg::Vec3d center = sphereCenter(onBox);
        const osg::Vec3d closest(std::clamp(center[0], boxCenter[0] - boxHalf[0], boxCenter[0] + boxHalf[0]),
                                 std::clamp(center[1], boxCenter[1] - boxHalf[1], boxCenter[1] + boxHalf[1]),
                                 std::clamp(center[2], boxCenter[2] - boxHalf[2], boxCenter[2] + boxHalf[2]));
        EXPECT_GE((center - closest).length(), radius - cPenetrationTolerance);
    }

    // Сфера: расстояние между центрами.
    EXPECT_GE((sphereCenter(onSphere) - sphereStatic).length(),
              radius + staticRadius - cPenetrationTolerance);

    // Капсула: расстояние от центра сферы до оси цилиндра.
    {
        const osg::Vec3d center = sphereCenter(onCapsule);
        const double along = std::clamp(center[0], capsuleCenter[0] - halfHeight, capsuleCenter[0] + halfHeight);
        const osg::Vec3d axisPoint(along, capsuleCenter[1], capsuleCenter[2]);
        EXPECT_GE((center - axisPoint).length(), radius + capsuleRadius - cPenetrationTolerance);
    }
}

TEST_F(PhysicsBackendFixture, InvalidRequestsAreRejected)
{
    const RagdollHandle handle{0, 0};
    const SkeletonPose pose = adapter->readPose();

    // Число преобразований не совпадает с профилем.
    SkeletonPose shortPose = pose;
    shortPose.pop_back();
    EXPECT_FALSE(backend.createInstanceBodies(handle, profile, shortPose, {}, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(backend.hasInstance(handle));

    // Скорости заданы не для всех тел.
    RagdollInitialMotion partial;
    partial.linear.push_back(osg::Vec3d(1.0, 0.0, 0.0));
    EXPECT_FALSE(backend.createInstanceBodies(handle, profile, pose, partial, error));
    EXPECT_FALSE(error.empty());

    // Нечисловая поза.
    SkeletonPose invalid = pose;
    invalid[2].position = osg::Vec3d(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0);
    EXPECT_FALSE(backend.createInstanceBodies(handle, profile, invalid, {}, error));
    EXPECT_FALSE(error.empty());

    // Неудачные попытки не оставляют тел: экземпляр создаётся.
    EXPECT_TRUE(backend.createInstanceBodies(handle, profile, pose, {}, error)) << error;
    EXPECT_TRUE(backend.hasInstance(handle));

    // Повторное создание для того же экземпляра отклоняется.
    EXPECT_FALSE(backend.createInstanceBodies(handle, profile, pose, {}, error));
    EXPECT_FALSE(error.empty());

    // Воздействия к несуществующим телам и экземплярам безопасны.
    const osg::Vec3d push(1.0, 0.0, 0.0);
    backend.applyForce(handle, 255, push);
    backend.applyForceAt(handle, 255, push, osg::Vec3d());
    backend.applyTorque(handle, 255, push);
    backend.applyImpulse(RagdollHandle::invalid(), 0, push);
    backend.applyImpulseAt(RagdollHandle::invalid(), 0, push, osg::Vec3d());
    backend.applyAngularImpulse(handle, 255, push);
    step(1);
}

TEST_F(PhysicsBackendFixture, RemovingInstanceReleasesBodies)
{
    const RagdollHandle handle = createInstance(adapter->readPose());
    ASSERT_TRUE(backend.hasInstance(handle));

    backend.removeInstanceBodies(handle);
    EXPECT_FALSE(backend.hasInstance(handle));
    EXPECT_EQ(backend.instanceContactEvents(handle), 0u);

    SkeletonPose pose;
    backend.readInstancePose(handle, pose);
    EXPECT_TRUE(pose.empty());

    // Тела уничтожены, слоты системы свободны: экземпляр создаётся заново и шаг идёт.
    step(10);
    EXPECT_TRUE(backend.createInstanceBodies(handle, profile, adapter->readPose(), {}, error)) << error;
    step(10);

    // Повторное удаление безопасно.
    backend.removeInstanceBodies(handle);
    backend.removeInstanceBodies(handle);
    EXPECT_FALSE(backend.hasInstance(handle));
}
