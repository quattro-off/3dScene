#include "testUtils.h"

#include <gtest/gtest.h>

#include "ragdoll/ragdollManager.h"

#include <cmath>
#include <limits>
#include <memory>
#include <numbers>

// Тесты RagdollManager (спецификация § 21.1): создание и удаление экземпляров,
// handle с поколением, аккумулятор времени и фиксированный шаг (§ 14.1), запись
// позы в скелет (§ 10.6), внешние воздействия и статическое окружение.
// Допуски --- ТЗ § 12: положения 1 мм (п. 2), относительные 1 % (п. 3--5).

namespace
{
    using ragdoll::InstanceState;
    using ragdoll::RagdollHandle;
    using ragdoll::SkeletonPose;

    constexpr double cGravity = 9.81;
    constexpr double cPositionTolerance = 1.0e-3;              // 1 мм
    constexpr double cRelativeTolerance = 0.01;                // 1 %

    class ManagerFixture : public TypeVFixture
    {
    protected:
        // Экземпляр в состоянии Inactive для скелета фикстуры.
        RagdollHandle createInstance()
        {
            const RagdollHandle handle = manager.create(profile, *adapter);
            EXPECT_TRUE(handle.isValid()) << manager.lastError();
            return handle;
        }

        // Активирует экземпляр.
        RagdollHandle activateInstance()
        {
            const RagdollHandle handle = createInstance();
            EXPECT_TRUE(manager.activate(handle)) << manager.lastError();
            return handle;
        }

        // Поднимает скелет целиком: сдвиг корня не меняет позу относительно корня.
        void liftSkeleton(double height)
        {
            skeleton.world_root_position += osg::Vec3d(0.0, height, 0.0);
        }

        double step() const
        {
            return profile.world.fixedTimestep;
        }

        // Число подшагов за шаг физики.
        int substeps() const
        {
            return profile.world.substeps;
        }

        // Путь свободного падения за steps шагов физики (дискретность движка).
        double freeFall(size_t steps) const
        {
            return test::freeFallDistance(cGravity, steps * size_t(substeps()), step() / substeps());
        }

        // Относительный запас к пути свободного падения за steps шагов.
        double freeFallTolerance(size_t steps) const
        {
            return test::freeFallTolerance(profile.bodies[0].linearDamping, steps * step());
        }

        // Текущее (не интерполированное) положение рамки тела index активного экземпляра.
        osg::Vec3d bodyPosition(RagdollHandle handle, size_t index)
        {
            ragdoll::RagdollDebugData data;
            manager.collectDebugData(data);
            for (const ragdoll::DebugBody& body : data.bodies)
                if (body.instance == handle && size_t(body.body) == index) return body.transform.position;
            ADD_FAILURE() << "body " << index << " of the instance is not in the debug data";
            return osg::Vec3d();
        }

        // Второй скелет fixture: живёт дольше менеджера (объявлен раньше него).
        void createSecondSkeleton(const osg::Vec3d& offset)
        {
            secondSkeleton = std::make_unique<skel::Skeleton>();
            ASSERT_TRUE(secondSkeleton->load(test::skeletonPath()));
            secondAdapter.reset(ragdoll::createSkeletonAdapter(*secondSkeleton).release());
            ASSERT_NE(secondAdapter, nullptr);
            secondSkeleton->world_root_position += offset;
        }

        std::unique_ptr<skel::Skeleton> secondSkeleton;
        std::unique_ptr<ragdoll::SkeletonAdapter> secondAdapter;
        ragdoll::RagdollManager manager;
    };
}

TEST_F(ManagerFixture, CreateReturnsInactiveInstance)
{
    const RagdollHandle handle = createInstance();
    EXPECT_TRUE(manager.lastError().empty());

    const ragdoll::RagdollInstance* instance = manager.get(handle);
    ASSERT_NE(instance, nullptr);
    EXPECT_EQ(instance->state(), InstanceState::Inactive);
    EXPECT_TRUE(instance->handle() == handle);
    EXPECT_EQ(&instance->skeleton(), adapter.get());
    EXPECT_EQ(&instance->profile(), &profile);

    EXPECT_EQ(manager.inactiveCount(), 1u);
    EXPECT_EQ(manager.activeCount(), 0u);
    EXPECT_EQ(manager.stableCount(), 0u);
    EXPECT_EQ(manager.statistics().stepCount, 0u);
}

TEST_F(ManagerFixture, SecondInstanceForSameSkeletonIsRejected)
{
    // Позу одного скелета пишут либо источник позы, либо один Ragdoll (§ 16.4).
    const RagdollHandle first = createInstance();
    const RagdollHandle second = manager.create(profile, *adapter);
    EXPECT_FALSE(second.isValid());
    EXPECT_FALSE(manager.lastError().empty());
    EXPECT_NE(manager.get(first), nullptr);
    EXPECT_EQ(manager.inactiveCount(), 1u);
}

TEST_F(ManagerFixture, CreateRejectsProfileNotMatchingSkeleton)
{
    ragdoll::RagdollProfile alien = profile;
    alien.bodies[0].driver = "no_such_bone";
    EXPECT_FALSE(manager.create(alien, *adapter).isValid());
    EXPECT_FALSE(manager.lastError().empty());
    EXPECT_EQ(manager.inactiveCount(), 0u);

    EXPECT_FALSE(manager.create(ragdoll::RagdollProfile{}, *adapter).isValid());
    EXPECT_FALSE(manager.lastError().empty());

    // После отказов корректный профиль принимается.
    EXPECT_TRUE(createInstance().isValid());
}

TEST_F(ManagerFixture, ActivateKeepsThePoseOfTheSource)
{
    // ТЗ § 12, п. 2 и п. 13: при переключении поза скелета не меняется --- до первого
    // шага физики менеджер в скелет ничего не пишет.
    liftSkeleton(6.0);
    const SkeletonPose before = adapter->readPose();
    const RagdollHandle handle = createInstance();

    EXPECT_TRUE(manager.activate(handle)) << manager.lastError();
    EXPECT_EQ(manager.activeCount(), 1u);
    EXPECT_EQ(manager.inactiveCount(), 0u);
    ASSERT_NE(manager.get(handle), nullptr);
    EXPECT_EQ(manager.get(handle)->state(), InstanceState::Active);

    manager.update(0.5 * step());
    const SkeletonPose after = adapter->readPose();
    ASSERT_EQ(after.size(), before.size());
    for (size_t i = 0; i < after.size(); ++i)
    {
        SCOPED_TRACE(profile.bodies[i].id);
        EXPECT_LE((after[i].position - before[i].position).length(), cPositionTolerance);
        EXPECT_LE(test::rotationBetween(after[i].orientation, before[i].orientation),
                  0.1 * std::numbers::pi / 180.0);
    }

    // Повторная активация отклоняется.
    EXPECT_FALSE(manager.activate(handle));
    EXPECT_FALSE(manager.lastError().empty());
}

TEST_F(ManagerFixture, UpdateRunsFixedStepsAndDiscardsExcess)
{
    // Спецификация § 14.1: аккумулятор времени, не более maxStepsPerFrame шагов за кадр.
    const RagdollHandle handle = activateInstance();
    EXPECT_EQ(handle.index, 0u);
    const double timestep = step();
    const size_t maxSteps = size_t(profile.world.maxStepsPerFrame);

    // Меньше шага --- физика не идёт.
    manager.update(0.5 * timestep);
    EXPECT_EQ(manager.statistics().stepCount, 0u);

    manager.update(0.75 * timestep);
    EXPECT_EQ(manager.statistics().stepCount, 1u);          // накопилось 1,25 шага

    manager.update(2.0 * timestep);
    EXPECT_EQ(manager.statistics().stepCount, 3u);

    // Затянувшийся кадр: шагов не больше предела, остаток времени отбрасывается.
    manager.update(100.0 * timestep);
    EXPECT_EQ(manager.statistics().stepCount, 3 + maxSteps);
    manager.update(0.5 * timestep);
    EXPECT_EQ(manager.statistics().stepCount, 3 + maxSteps);

    // Отрицательное и нечисловое время кадра приравнивается к нулю.
    manager.update(-5.0);
    manager.update(std::numeric_limits<double>::quiet_NaN());
    manager.update(std::numeric_limits<double>::infinity());
    EXPECT_EQ(manager.statistics().stepCount, 3 + maxSteps);

    EXPECT_GT(manager.statistics().lastStepSeconds, 0.0);
}

TEST_F(ManagerFixture, DestroyedHandleDoesNotMatchNewInstance)
{
    const RagdollHandle first = createInstance();
    manager.destroy(first);
    EXPECT_EQ(manager.get(first), nullptr);
    EXPECT_EQ(manager.inactiveCount(), 0u);
    EXPECT_FALSE(manager.activate(first));

    // Слот занимает новый экземпляр: индекс тот же, поколение другое.
    const RagdollHandle second = createInstance();
    EXPECT_EQ(second.index, first.index);
    EXPECT_EQ(second.generation, first.generation + 1);
    ASSERT_NE(manager.get(second), nullptr);
    EXPECT_EQ(manager.get(second)->state(), InstanceState::Inactive);

    // Устаревший handle не находит новый экземпляр.
    EXPECT_FALSE(manager.activate(first));
    EXPECT_EQ(manager.get(first), nullptr);
    EXPECT_FALSE(manager.applyImpulse(first, 0, osg::Vec3d(1.0, 0.0, 0.0)));

    // Повторный destroy и недействительный handle безопасны.
    manager.destroy(first);
    manager.destroy(RagdollHandle::invalid());
    EXPECT_NE(manager.get(second), nullptr);
}

TEST_F(ManagerFixture, DestroyStopsWritingPoseIntoSkeleton)
{
    liftSkeleton(6.0);
    const RagdollHandle handle = activateInstance();
    for (int i = 0; i < 3; ++i) manager.update(step());

    manager.destroy(handle);
    EXPECT_EQ(manager.get(handle), nullptr);
    EXPECT_EQ(manager.activeCount(), 0u);
    EXPECT_EQ(manager.inactiveCount(), 0u);
    EXPECT_EQ(manager.stableCount(), 0u);

    // Скелет сохраняет последнюю записанную позу.
    const SkeletonPose frozen = adapter->readPose();
    for (int i = 0; i < 10; ++i) manager.update(step());
    const SkeletonPose later = adapter->readPose();
    ASSERT_EQ(later.size(), frozen.size());
    for (size_t i = 0; i < later.size(); ++i)
        EXPECT_LE((later[i].position - frozen[i].position).length(), 1.0e-9) << profile.bodies[i].id;

    // Скелет свободен: для него создаётся и активируется новый экземпляр.
    const RagdollHandle next = activateInstance();
    EXPECT_EQ(next.index, handle.index);
    EXPECT_EQ(manager.activeCount(), 1u);
}

TEST_F(ManagerFixture, SkeletonReceivesInterpolatedPose)
{
    // Спецификация § 10.6: скелет получает позу между предыдущим и текущим шагами
    // физики, alpha = accumulator / fixedTimestep. Падение свободное (ТЗ § 12, п. 5).
    liftSkeleton(6.0);
    const osg::Vec3d start = adapter->readPose()[0].position;
    const RagdollHandle handle = activateInstance();
    const double timestep = step();
    const int steps = 30;

    // После целого числа шагов показывается состояние предыдущего шага (alpha = 0).
    for (int i = 0; i < steps; ++i) manager.update(timestep);
    const double shownDrop = freeFall(steps - 1);
    const osg::Vec3d atGrid = adapter->readPose()[0].position;
    EXPECT_NEAR(start[1] - atGrid[1], shownDrop, shownDrop * freeFallTolerance(steps - 1));

    // Через полшага показывается середина между состояниями двух шагов.
    manager.update(0.5 * timestep);
    const osg::Vec3d midway = adapter->readPose()[0].position;
    const double nextDrop = freeFall(steps);
    EXPECT_NEAR(start[1] - midway[1], 0.5 * (shownDrop + nextDrop),
                cPositionTolerance + 0.5 * nextDrop * freeFallTolerance(steps));

    // Отображаемая поза не возвращается в физику: тело по-прежнему на 30-м шаге.
    const osg::Vec3d current = bodyPosition(handle, 0);
    EXPECT_NEAR(start[1] - current[1], nextDrop, nextDrop * freeFallTolerance(steps));
}

TEST_F(ManagerFixture, ImpulsesApplyOnlyToActiveInstances)
{
    const RagdollHandle handle = createInstance();
    const osg::Vec3d push(1.0, 0.0, 0.0);

    EXPECT_FALSE(manager.applyForce(handle, 0, push));
    EXPECT_FALSE(manager.applyForceAt(handle, 0, push, osg::Vec3d()));
    EXPECT_FALSE(manager.applyTorque(handle, 0, push));
    EXPECT_FALSE(manager.applyImpulse(handle, 0, push));
    EXPECT_FALSE(manager.applyImpulseAt(handle, 0, push, osg::Vec3d()));
    EXPECT_FALSE(manager.applyAngularImpulse(handle, 0, push));

    EXPECT_TRUE(manager.activate(handle)) << manager.lastError();
    EXPECT_TRUE(manager.applyForce(handle, 0, push));
    EXPECT_TRUE(manager.applyForceAt(handle, 0, push, osg::Vec3d()));
    EXPECT_TRUE(manager.applyTorque(handle, 0, push));
    EXPECT_TRUE(manager.applyImpulse(handle, 0, push));
    EXPECT_TRUE(manager.applyImpulseAt(handle, 0, push, osg::Vec3d()));
    EXPECT_TRUE(manager.applyAngularImpulse(handle, 0, push));

    // Индекс тела вне профиля и недействительный handle отклоняются.
    EXPECT_FALSE(manager.applyImpulse(handle, 255, push));
    EXPECT_FALSE(manager.applyForce(RagdollHandle::invalid(), 0, push));

    manager.destroy(handle);
    EXPECT_FALSE(manager.applyForce(handle, 0, push));
    EXPECT_FALSE(manager.applyImpulse(handle, 0, push));
}

TEST_F(ManagerFixture, ImpulseAndForceChangeMotionOfBodies)
{
    // Два одинаковых экземпляра: обоим сообщается импульс (скорость 2 м/с вверх всем
    // телам), второму дополнительно --- сила F = m*a на один шаг физики. Разность
    // траекторий не зависит от гравитации, демпфирования и схемы интегрирования.
    createSecondSkeleton(osg::Vec3d(3.0, 6.0, 0.0));

    liftSkeleton(6.0);
    const osg::Vec3d start = adapter->readPose()[0].position;
    const RagdollHandle plain = activateInstance();
    const RagdollHandle pushed = manager.create(profile, *secondAdapter);
    ASSERT_TRUE(pushed.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(pushed)) << manager.lastError();

    const double addedSpeed = 2.0;
    const double acceleration = 100.0;       // м/с²
    for (size_t body = 0; body < profile.bodies.size(); ++body)
    {
        const double mass = profile.bodies[body].mass;
        ASSERT_TRUE(manager.applyImpulse(plain, ragdoll::RagdollBodyId(body),
                                         osg::Vec3d(0.0, addedSpeed * mass, 0.0)));
        ASSERT_TRUE(manager.applyImpulse(pushed, ragdoll::RagdollBodyId(body),
                                         osg::Vec3d(0.0, addedSpeed * mass, 0.0)));
        ASSERT_TRUE(manager.applyForce(pushed, ragdoll::RagdollBodyId(body),
                                       osg::Vec3d(0.0, acceleration * mass, 0.0)));
    }

    // Вклад силы за один шаг: k подшагов, скорость растёт на a*h в каждом, положение ---
    // после скорости. Затем --- путь с набранной за шаг скоростью a*t.
    const double timestep = step();
    const double k = double(substeps());
    const double forceLeg = 0.5 * acceleration * timestep * timestep * (k + 1.0) / k;
    const double coastLeg = acceleration * timestep * timestep;

    // Первый шаг: сила действует.
    manager.update(timestep);
    const double first = bodyPosition(pushed, 0)[1] - bodyPosition(plain, 0)[1];
    EXPECT_NEAR(first, forceLeg, cRelativeTolerance * forceLeg);

    // Импульс сообщил всем телам скорость addedSpeed: путь отличается от свободного
    // падения за шаг на addedSpeed*t.
    const osg::Vec3d plainNow = bodyPosition(plain, 0);
    const double plainLeg = addedSpeed * timestep - freeFall(1);
    EXPECT_NEAR(plainNow[1] - start[1], plainLeg, 0.002 * addedSpeed * timestep + freeFall(1) * freeFallTolerance(1));

    // Второй шаг: силы уже нет, разность растёт только за счёт набранной скорости.
    // Действуй сила дольше шага, разность была бы 2*forceLeg + coastLeg.
    manager.update(timestep);
    const double second = bodyPosition(pushed, 0)[1] - bodyPosition(plain, 0)[1];
    EXPECT_NEAR(second, forceLeg + coastLeg, cRelativeTolerance * coastLeg);
}

TEST_F(ManagerFixture, InstancesOfDifferentSkeletonsAreIndependent)
{
    createSecondSkeleton(osg::Vec3d(3.0, 6.0, 0.0));

    const RagdollHandle first = createInstance();
    const RagdollHandle second = manager.create(profile, *secondAdapter);    ASSERT_TRUE(second.isValid()) << manager.lastError();
    EXPECT_NE(second.index, first.index);
    EXPECT_EQ(manager.inactiveCount(), 2u);

    // Активен только второй: физика идёт, его скелет движется, первый не тронут.
    EXPECT_TRUE(manager.activate(second)) << manager.lastError();
    const SkeletonPose untouched = adapter->readPose();
    for (int i = 0; i < 30; ++i) manager.update(step());
    EXPECT_EQ(manager.activeCount(), 1u);
    EXPECT_EQ(manager.inactiveCount(), 1u);

    const SkeletonPose stillUntouched = adapter->readPose();
    ASSERT_EQ(stillUntouched.size(), untouched.size());
    for (size_t i = 0; i < stillUntouched.size(); ++i)
        EXPECT_LE((stillUntouched[i].position - untouched[i].position).length(), 1.0e-9);

    // Второй скелет поднят на 6 м и показывается в состоянии 29-го шага: упал на путь
    // свободного падения за 29 шагов.
    const SkeletonPose moved = secondAdapter->readPose();
    ASSERT_EQ(moved.size(), untouched.size());
    const double drop = freeFall(29);
    EXPECT_NEAR(moved[0].position[1] - untouched[0].position[1], 6.0 - drop,
                drop * freeFallTolerance(29));

    // destroyAllFor() снимает экземпляры только указанного адаптера.
    manager.destroyAllFor(*secondAdapter);
    EXPECT_EQ(manager.get(second), nullptr);
    EXPECT_NE(manager.get(first), nullptr);
    EXPECT_EQ(manager.activeCount(), 0u);
    EXPECT_EQ(manager.inactiveCount(), 1u);
}

TEST_F(ManagerFixture, StaticBodiesAreRegisteredAndRemoved)
{
    const osg::Vec3d zero(0.0, 0.0, 0.0);
    const ragdoll::StaticBodyHandle plane = manager.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), zero);
    EXPECT_TRUE(manager.lastError().empty());
    const ragdoll::StaticBodyHandle box = manager.addStaticBox(osg::Vec3d(2.0, 0.5, 0.0), osg::Quatd(),
                                                                osg::Vec3d(0.5, 0.5, 0.5));
    const ragdoll::StaticBodyHandle sphere = manager.addStaticSphere(osg::Vec3d(-2.0, 0.5, 0.0), 0.5);
    const ragdoll::StaticBodyHandle capsule = manager.addStaticCapsule(osg::Vec3d(0.0, 0.5, 2.0), osg::Quatd(),
                                                                        0.5, 0.2);
    EXPECT_TRUE(plane.isValid());
    EXPECT_TRUE(box.isValid());
    EXPECT_TRUE(sphere.isValid());
    EXPECT_TRUE(capsule.isValid());
    EXPECT_EQ(box.index, plane.index + 1);

    // Недопустимые параметры отклоняются с текстом ошибки.
    EXPECT_FALSE(manager.addStaticBox(zero, osg::Quatd(), zero).isValid());
    EXPECT_FALSE(manager.lastError().empty());
    EXPECT_FALSE(manager.addStaticSphere(zero, -1.0).isValid());
    EXPECT_FALSE(manager.lastError().empty());

    // Слот удалённого тела занимает новое тело.
    manager.removeStaticBody(box);
    const ragdoll::StaticBodyHandle again = manager.addStaticBox(zero, osg::Quatd(), osg::Vec3d(1.0, 1.0, 1.0));
    EXPECT_TRUE(again.isValid());
    EXPECT_EQ(again.index, box.index);
    EXPECT_NE(again.generation, box.generation);

    // Удаление по устаревшему и недействительному handle безопасно.
    manager.removeStaticBody(box);
    manager.removeStaticBody(ragdoll::StaticBodyHandle::invalid());

    // clear() снимает всё статическое окружение: падение снова свободное.
    manager.clear();
    liftSkeleton(6.0);
    const osg::Vec3d start = adapter->readPose()[0].position;
    const RagdollHandle handle = activateInstance();
    for (int i = 0; i < 30; ++i) manager.update(step());

    // Показывается состояние предыдущего (29-го) шага.
    const double expected = freeFall(29);
    const osg::Vec3d shown = adapter->readPose()[0].position;
    EXPECT_NEAR(start[1] - shown[1], expected, expected * freeFallTolerance(29));
    EXPECT_EQ(handle.index, 0u);
}

TEST_F(ManagerFixture, StatisticsCountStepsAndContacts)
{
    liftSkeleton(0.3);
    ASSERT_TRUE(manager.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d()).isValid());
    activateInstance();

    // Счётчики контактов --- за последний шаг; события собираются по ходу падения.
    size_t added = 0;
    for (int i = 0; i < 120; ++i)
    {
        manager.update(step());
        added += manager.statistics().contactAdded;
    }
    EXPECT_EQ(manager.statistics().stepCount, 120u);
    EXPECT_GT(added, 0u);
    EXPECT_GT(manager.statistics().lastStepSeconds, 0.0);
    EXPECT_EQ(manager.statistics().stableForcedCount, 0u);
}

TEST_F(ManagerFixture, DebugDataListsBodiesJointsAndContacts)
{
    ragdoll::RagdollDebugData data;
    manager.collectDebugData(data);
    EXPECT_TRUE(data.bodies.empty());
    EXPECT_TRUE(data.joints.empty());
    EXPECT_TRUE(data.contactPoints.empty());

    const RagdollHandle handle = activateInstance();
    manager.collectDebugData(data);
    ASSERT_EQ(data.bodies.size(), profile.bodies.size());
    EXPECT_EQ(data.joints.size(), profile.joints.size());
    for (size_t i = 0; i < data.bodies.size(); ++i)
    {
        SCOPED_TRACE(profile.bodies[i].id);
        EXPECT_TRUE(data.bodies[i].instance == handle);
        EXPECT_EQ(data.bodies[i].body, i);
        EXPECT_EQ(data.bodies[i].state, InstanceState::Active);
    }

    // Коробки стоп в bind pose стоят на плоскости Y = 0 --- контакты с первого шага.
    ASSERT_TRUE(manager.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d()).isValid());
    manager.update(step());

    manager.collectDebugData(data);
    ASSERT_FALSE(data.contactPoints.empty());
    EXPECT_EQ(data.contactPoints.size(), data.contactNormals.size());
    for (size_t i = 0; i < data.contactPoints.size(); ++i)
    {
        EXPECT_NEAR(data.contactNormals[i].length(), 1.0, 1.0e-4) << i;
        EXPECT_GE(data.contactPoints[i][1], -cPositionTolerance) << i;
    }
}

TEST_F(ManagerFixture, ClearRemovesEverythingAndResetsStatistics)
{
    liftSkeleton(6.0);
    activateInstance();
    ASSERT_TRUE(manager.addStaticBox(osg::Vec3d(0.0, -5.0, 0.0), osg::Quatd(), osg::Vec3d(10.0, 0.5, 10.0)).isValid());
    for (int i = 0; i < 5; ++i) manager.update(step());
    EXPECT_EQ(manager.statistics().stepCount, 5u);

    manager.clear();
    EXPECT_EQ(manager.activeCount(), 0u);
    EXPECT_EQ(manager.inactiveCount(), 0u);
    EXPECT_EQ(manager.stableCount(), 0u);
    EXPECT_EQ(manager.statistics().stepCount, 0u);

    // После clear() экземпляры создаются снова: слоты свободны, мир работоспособен.
    const RagdollHandle handle = activateInstance();
    EXPECT_EQ(handle.index, 0u);
    manager.update(step());
    EXPECT_EQ(manager.statistics().stepCount, 1u);
}
