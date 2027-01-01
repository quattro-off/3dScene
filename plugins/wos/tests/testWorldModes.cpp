#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <string>
#include <vector>

// World (Engine_Logic § 1–§ 9): режимы Edit / Simulation / Pause, матрица режимов,
// фиксированный шаг, baseline, Stop-восстановление, очереди игровых операций,
// хуки физики.

namespace
{
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    constexpr double kStep = 1.0 / 60.0;

    // Фиктивный физический шаг: считает вызовы публичного интерфейса.
    struct FakePhysics : public wos::IPhysicsStep
    {
        int added = 0;
        int removing = 0;
        int modified = 0;
        int steps = 0;
        int started = 0;
        int paused = 0;
        int stopped = 0;
        double lastStep = 0.0;

        void objectAdded(wos::WorldObject&) override { ++added; }
        void objectRemoving(wos::WorldObject&) override { ++removing; }
        void objectModified(wos::WorldObject&) override { ++modified; }
        void step(wos::World&, double deltaTime) override { ++steps; lastStep = deltaTime; }
        void simulationStarted(wos::World&) override { ++started; }
        void simulationPaused() override { ++paused; }
        void simulationStopped() override { ++stopped; }
    };

    class WorldFixture : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            world.setDiagnosticHandler([this](const wos::Error& error) { diagnostics.push_back(error); });
        }

        // Создаёт объект в Edit; при ошибке тест падает, возвращается недействительный id.
        wos::ObjectID create(const wos::ObjectState& state)
        {
            auto id = world.create(state);
            if (!id)
            {
                ADD_FAILURE() << id.error().text();
                return wos::ObjectID::invalid();
            }
            return *id;
        }

        void play()
        {
            auto played = world.play();
            ASSERT_TRUE(played) << played.error().text();
        }

        void pause()
        {
            auto paused = world.pause();
            ASSERT_TRUE(paused) << paused.error().text();
        }

        void stop()
        {
            auto stopped = world.stop();
            ASSERT_TRUE(stopped) << stopped.error().text();
        }

        wos::World world;
        std::vector<wos::Error> diagnostics;
    };

    wos::DamageEvent damage(wos::ObjectID target, double amount)
    {
        wos::DamageEvent event;
        event.target = target;
        event.amount = amount;
        event.type = wos::DamageType::Kinetic;
        return event;
    }
}

TEST_F(WorldFixture, StartsInEditEmptyAndClean)
{
    EXPECT_EQ(world.mode(), wos::SceneMode::Edit);
    EXPECT_TRUE(world.canEdit());
    EXPECT_EQ(world.objectCount(), 0u);
    EXPECT_FALSE(world.isDirty());
    EXPECT_FALSE(world.hasBaseline());
    EXPECT_TRUE(world.scenePath().empty());
    EXPECT_DOUBLE_EQ(world.floorHeight(), 0.0);
    EXPECT_EQ(world.stepCount(), 0u);
    EXPECT_DOUBLE_EQ(world.timing().fixedTimestep, kStep);
    EXPECT_EQ(world.timing().maxSubsteps, 5);
}

TEST_F(WorldFixture, CreateAssignsUniqueIdsInOrderAndMarksDirty)
{
    const wos::ObjectID character = create(test::characterState());
    const wos::ObjectID crate = create(test::physicalState());
    const wos::ObjectID ground = create(test::staticState());
    const wos::ObjectID hangar = create(test::structuralState());
    ASSERT_TRUE(character.isValid());
    ASSERT_TRUE(crate.isValid());
    ASSERT_TRUE(ground.isValid());
    ASSERT_TRUE(hangar.isValid());

    // Устойчивые, уникальные, возрастающие; не переиспользуются.
    EXPECT_LT(character.value, crate.value);
    EXPECT_LT(crate.value, ground.value);
    EXPECT_LT(ground.value, hangar.value);

    EXPECT_EQ(world.objectCount(), 4u);
    EXPECT_TRUE(world.isDirty());
    EXPECT_EQ(world.find(character)->category(), wos::ObjectCategory::Character);
    EXPECT_NE(world.findAs<wos::Character>(character), nullptr);
    EXPECT_EQ(world.findAs<wos::PhysicalAsset>(character), nullptr);
    EXPECT_EQ(world.find(wos::ObjectID::of(hangar.value + 100)), nullptr);

    std::vector<wos::WorldObject*> all;
    world.enumerate(all);
    ASSERT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0]->id(), character);
    EXPECT_EQ(all[3]->id(), hangar);

    std::vector<wos::PhysicalAsset*> assets;
    world.enumerate(assets);
    ASSERT_EQ(assets.size(), 1u);
    EXPECT_EQ(assets[0]->id(), crate);
}

TEST_F(WorldFixture, InvalidObjectIsNotPublishedAndErrorIsRecorded)
{
    wos::ObjectState bad = test::characterState();
    bad.resource = "characters/missing";
    bad.character.health = kNaN;
    auto rejected = world.create(bad);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, wos::ErrorCode::InvalidArgument);
    EXPECT_EQ(rejected.error().resource, "characters/missing");
    EXPECT_NE(rejected.error().message.find("currentHealth"), std::string::npos) << rejected.error().text();

    EXPECT_EQ(world.objectCount(), 0u);
    EXPECT_FALSE(world.isDirty()) << "неудачная публикация — не изменение";
    ASSERT_EQ(diagnostics.size(), 1u);
    EXPECT_EQ(diagnostics[0].code, wos::ErrorCode::InvalidArgument);
    EXPECT_EQ(world.lastError().resource, "characters/missing");
    EXPECT_NE(world.lastError().text().find("characters/missing"), std::string::npos);
}

TEST_F(WorldFixture, EditingIsForbiddenInSimulation)
{
    const wos::ObjectID character = create(test::characterState());
    const wos::ObjectID crate = create(test::physicalState());
    const wos::SceneState snapshot = world.capture();
    play();
    ASSERT_EQ(world.mode(), wos::SceneMode::Simulation);
    EXPECT_FALSE(world.canEdit());

    const auto expectWrongMode = [&](std::expected<void, wos::Error> result, const char* operation)
    {
        ASSERT_FALSE(result) << operation;
        EXPECT_EQ(result.error().code, wos::ErrorCode::WrongMode) << operation;
        EXPECT_NE(result.error().message.find("Simulation"), std::string::npos) << result.error().text();
    };

    expectWrongMode(world.destroy(character), "destroy");
    expectWrongMode(world.rename(character, "X"), "rename");
    expectWrongMode(world.setTransform(character, wos::Transform{}), "setTransform");
    expectWrongMode(world.setObjectState(character, snapshot.objects[0]), "setObjectState");
    expectWrongMode(world.notifyModified(character), "notifyModified");
    expectWrongMode(world.setFloorHeight(1.0), "setFloorHeight");
    expectWrongMode(world.restore(snapshot), "restore");
    expectWrongMode(world.setObjectState(character, snapshot.objects[0]), "setObjectState");
    auto created = world.create(test::staticState());
    ASSERT_FALSE(created);
    EXPECT_EQ(created.error().code, wos::ErrorCode::WrongMode);

    // Мир не изменился; зато игровые операции становятся в очередь.
    EXPECT_EQ(world.objectCount(), 2u);
    EXPECT_EQ(world.find(character)->name(), "Character_01");
    world.queueSpawn(test::staticState());
    world.queueDestroy(crate);
    world.queueDamage(damage(character, 1.0));
    EXPECT_EQ(world.pendingSpawns(), 1u);
    EXPECT_EQ(world.pendingDestroys(), 1u);
    EXPECT_EQ(world.pendingDamage(), 1u);
}

TEST_F(WorldFixture, FrameDoesNothingOutsideSimulation)
{
    const wos::ObjectID character = create(test::characterState());
    wos::CharacterCommand moving;
    moving.moveDirection = osg::Vec3d(1.0, 0.0, 0.0);
    world.findAs<wos::Character>(character)->behaviour.command = moving;

    world.frame(1.0);
    world.frame(kStep);
    EXPECT_EQ(world.stepCount(), 0u);
    EXPECT_EQ(world.findAs<wos::Character>(character)->behaviour.command, moving) << "Edit не обновляет контроллеры";

    // Очереди игровых операций исполняются только на границе подшага Simulation.
    play();
    world.queueDamage(damage(character, 10.0));
    pause();
    world.frame(1.0);
    EXPECT_EQ(world.stepCount(), 0u) << "Pause замораживает";
    EXPECT_EQ(world.pendingDamage(), 1u) << "в Pause очереди не исполняются";
    EXPECT_EQ(world.findAs<wos::Character>(character)->health.currentHealth, 100.0);
}

TEST_F(WorldFixture, PlayCreatesBaselineAndFramesRunFixedSteps)
{
    const wos::ObjectID character = create(test::characterState());
    create(test::physicalState());
    test::TempFile file;
    auto saved = world.save(file.path());
    ASSERT_TRUE(saved) << saved.error().text();
    ASSERT_FALSE(world.isDirty());

    play();
    EXPECT_EQ(world.mode(), wos::SceneMode::Simulation);
    EXPECT_TRUE(world.hasBaseline());
    EXPECT_EQ(world.baseline(), world.capture());
    EXPECT_FALSE(world.isDirty()) << "Play сам по себе ничего не меняет";
    EXPECT_TRUE(diagnostics.empty());

    world.frame(kStep);
    EXPECT_EQ(world.stepCount(), 1u);
    world.frame(0.05);
    EXPECT_EQ(world.stepCount(), 4u) << "0.05 с — три подшага";
    world.frame(1.0);
    EXPECT_EQ(world.stepCount(), 9u) << "за кадр не более maxSubsteps";
    world.frame(0.0);
    world.frame(-1.0);
    world.frame(kNaN);
    EXPECT_EQ(world.stepCount(), 9u);
    EXPECT_EQ(world.find(character)->category(), wos::ObjectCategory::Character);
}

TEST_F(WorldFixture, PauseFreezesAndResumeContinues)
{
    create(test::characterState());
    play();
    world.frame(kStep);
    ASSERT_EQ(world.stepCount(), 1u);

    auto paused = world.pause();
    ASSERT_TRUE(paused) << paused.error().text();
    EXPECT_EQ(world.mode(), wos::SceneMode::Pause);
    EXPECT_TRUE(world.canEdit());
    world.frame(1.0);
    EXPECT_EQ(world.stepCount(), 1u) << "Pause: физика, AI, контроллеры не обновляются";

    auto resumed = world.resume();
    ASSERT_TRUE(resumed) << resumed.error().text();
    EXPECT_EQ(world.mode(), wos::SceneMode::Simulation);
    world.frame(kStep);
    EXPECT_EQ(world.stepCount(), 2u) << "Resume продолжает с замороженного состояния";
}

TEST_F(WorldFixture, WrongTransitionsAreRejected)
{
    // Edit: Pause, Resume и Stop не имеют смысла.
    EXPECT_EQ(world.pause().error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.resume().error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.stop().error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.mode(), wos::SceneMode::Edit);

    play();
    EXPECT_EQ(world.play().error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.resume().error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.mode(), wos::SceneMode::Simulation);

    pause();
    EXPECT_EQ(world.pause().error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.play().error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.mode(), wos::SceneMode::Pause);
    ASSERT_EQ(diagnostics.size(), 7u);
}

TEST_F(WorldFixture, FirstPlayBaselinesCurrentStateWhenNeverSaved)
{
    // Сцена не сохранялась: baseline — состояние на момент Play (Engine_Logic § 5).
    const wos::ObjectID character = create(test::characterState());
    const wos::ObjectID crate = create(test::physicalState());
    ASSERT_FALSE(world.hasBaseline());
    play();
    EXPECT_TRUE(world.hasBaseline());
    EXPECT_EQ(world.objectCount(), 2u);

    world.queueDestroy(crate);
    world.queueDamage(damage(character, 1000.0));
    world.frame(kStep);
    EXPECT_EQ(world.objectCount(), 1u);
    stop();
    EXPECT_EQ(world.objectCount(), 2u) << "Stop возвращает состояние на момент Play";
    EXPECT_NE(world.find(crate), nullptr);
    EXPECT_TRUE(world.findAs<wos::Character>(character)->isAlive());
}

TEST_F(WorldFixture, StopRestoresLastSavedState)
{
    const wos::ObjectID character = create(test::characterState());
    const wos::ObjectID crate = create(test::physicalState());
    test::TempFile file;
    ASSERT_TRUE(world.save(file.path())) << "Save в Edit — baseline";
    ASSERT_FALSE(world.isDirty());

    // Моделирование: персонаж погибает, ящик разрушается, появляется новый объект.
    std::vector<wos::DeathEvent> deaths;
    world.setDeathHandler([&](const wos::DeathEvent& event) { deaths.push_back(event); });
    play();
    world.queueDamage(damage(character, 1000.0));
    world.queueDamage(damage(crate, 1000.0));
    wos::ObjectState extra = test::staticState("Spawned");
    world.queueSpawn(extra);
    world.frame(kStep);
    ASSERT_EQ(world.objectCount(), 2u) << "персонаж остался (Remain), ящик удалён, статик создан";
    EXPECT_FALSE(world.findAs<wos::Character>(character)->isAlive());
    EXPECT_EQ(world.find(crate), nullptr);
    std::vector<wos::StaticAsset*> spawned;
    world.enumerate(spawned);
    ASSERT_EQ(spawned.size(), 1u);
    const wos::ObjectID spawnedId = spawned[0]->id();
    EXPECT_GT(spawnedId.value, crate.value);
    ASSERT_EQ(deaths.size(), 1u);
    EXPECT_TRUE(world.isDirty()) << "результаты моделирования — несохранённые изменения";

    // Pause: редактирование разрешено — удаляем ещё один объект.
    pause();
    ASSERT_TRUE(world.destroy(character));
    EXPECT_EQ(world.objectCount(), 1u);

    // Stop: всё возвращается к последнему сохранённому состоянию (Engine_Logic § 8).
    stop();
    EXPECT_EQ(world.mode(), wos::SceneMode::Edit);
    EXPECT_EQ(world.objectCount(), 2u);
    EXPECT_FALSE(world.isDirty()) << "Stop не сохраняет несохранённое: состояние равно последнему Save";

    const wos::WorldObject* restoredCharacter = world.find(character);
    const wos::WorldObject* restoredCrate = world.find(crate);
    ASSERT_NE(restoredCharacter, nullptr) << "удалённый после baseline восстановлен с прежним id";
    ASSERT_NE(restoredCrate, nullptr) << "разрушенный восстановлен";
    EXPECT_TRUE(world.findAs<wos::Character>(character)->isAlive());
    EXPECT_EQ(world.findAs<wos::Character>(character)->health.currentHealth, 100.0);
    EXPECT_EQ(world.findAs<wos::PhysicalAsset>(crate)->durability.currentDurability, 50.0);
    EXPECT_EQ(world.find(spawnedId), nullptr) << "созданный после baseline удалён";

    // Создание после Stop выдаёт свежий id — номера не переиспользуются.
    const wos::ObjectID fresh = create(test::staticState("Fresh"));
    EXPECT_GT(fresh.value, spawnedId.value);
}

TEST_F(WorldFixture, StopDiscardsPendingQueues)
{
    const wos::ObjectID character = create(test::characterState());
    const wos::ObjectID crate = create(test::physicalState());
    play();
    world.queueSpawn(test::staticState());
    world.queueDestroy(crate);
    world.queueDamage(damage(character, 1000.0));
    ASSERT_EQ(world.pendingSpawns(), 1u);

    // Ни одного подшага — отложенные операции текущего шага отменяются (§ 8, п. 3).
    stop();
    EXPECT_EQ(world.objectCount(), 2u);
    EXPECT_EQ(world.pendingSpawns(), 0u);
    EXPECT_EQ(world.pendingDestroys(), 0u);
    EXPECT_EQ(world.pendingDamage(), 0u);
    EXPECT_TRUE(world.findAs<wos::Character>(character)->isAlive());
}

TEST_F(WorldFixture, RestoreRecreatesDeletedWithSameIdAndKeepsFreshIds)
{
    const wos::ObjectID first = create(test::characterState("First"));
    const wos::ObjectID second = create(test::physicalState("Second"));
    const wos::SceneState snapshot = world.capture();

    ASSERT_TRUE(world.destroy(second));
    EXPECT_EQ(world.objectCount(), 1u);
    ASSERT_TRUE(world.restore(snapshot));
    EXPECT_EQ(world.objectCount(), 2u);
    ASSERT_NE(world.find(second), nullptr);
    EXPECT_EQ(world.find(second)->id(), second);
    EXPECT_EQ(world.find(second)->name(), "Second");

    const wos::ObjectID third = create(test::staticState("Third"));
    EXPECT_GT(third.value, second.value);
    EXPECT_NE(third, first);
    EXPECT_TRUE(world.isDirty());
}

TEST_F(WorldFixture, RestoreRejectsInvalidStateWithoutChangingWorld)
{
    create(test::characterState());
    create(test::physicalState());
    const wos::SceneState before = world.capture();

    wos::SceneState broken = before;
    broken.objects[0].character.health = kNaN;
    auto restored = world.restore(broken);
    ASSERT_FALSE(restored);
    EXPECT_EQ(restored.error().code, wos::ErrorCode::InvalidArgument);
    EXPECT_EQ(world.capture(), before) << "при ошибке мир не меняется";
    EXPECT_EQ(world.objectCount(), 2u);

    // Категория существующего объекта не совпадает — тоже отказ до изменений.
    wos::SceneState mismatched = before;
    mismatched.objects[1].category = wos::ObjectCategory::StructuralAsset;
    ASSERT_FALSE(world.restore(mismatched));
    EXPECT_EQ(world.capture(), before);
}

TEST_F(WorldFixture, FloorHeightAppliesToCreatedAndSavedInState)
{
    EXPECT_FALSE(world.setFloorHeight(kNaN));
    ASSERT_TRUE(world.setFloorHeight(2.0));
    EXPECT_DOUBLE_EQ(world.floorHeight(), 2.0);
    EXPECT_DOUBLE_EQ(world.capture().floorHeight, 2.0);

    wos::ObjectState state = test::physicalState("OnFloor");
    state.transform.position = osg::Vec3d(3.0, 0.0, 4.0);
    const wos::ObjectID onFloor = create(state);
    EXPECT_EQ(world.find(onFloor)->transform().position, osg::Vec3d(3.0, 0.0, 4.0)) << "по умолчанию — Transform из описания";

    const wos::ObjectID lifted = world.create(state, 0.5).value_or(wos::ObjectID::invalid());
    ASSERT_TRUE(lifted.isValid());
    EXPECT_EQ(world.find(lifted)->transform().position, osg::Vec3d(3.0, 2.5, 4.0)) << "y = floor_height + aboveFloor";
}

TEST_F(WorldFixture, SetTransformNormalizesAndNotifiesPhysics)
{
    const wos::ObjectID character = create(test::characterState());
    FakePhysics physics;
    world.setPhysics(&physics);
    ASSERT_EQ(physics.added, 1);
    ASSERT_EQ(physics.modified, 0);

    wos::Transform transform;
    transform.position = osg::Vec3d(1.0, 2.0, 3.0);
    transform.rotation = osg::Quatd(0.0, 0.0, 2.0, 2.0);
    transform.scale = osg::Vec3d(1.0, 1.0, 1.0);
    ASSERT_TRUE(world.setTransform(character, transform));
    EXPECT_EQ(world.find(character)->transform().position, osg::Vec3d(1.0, 2.0, 3.0));
    EXPECT_NEAR(world.find(character)->transform().rotation.length(), 1.0, 1e-12);
    EXPECT_EQ(physics.modified, 1);

    const wos::Transform before = world.find(character)->transform();
    transform.scale = osg::Vec3d(0.0, 1.0, 1.0);
    EXPECT_FALSE(world.setTransform(character, transform));
    EXPECT_EQ(world.find(character)->transform(), before) << "некорректный Transform не применяется";
    EXPECT_EQ(physics.modified, 1);
    EXPECT_EQ(world.lastError().code, wos::ErrorCode::InvalidArgument);
}

TEST_F(WorldFixture, PhysicsHooksFollowObjectLifecycle)
{
    const wos::ObjectID character = create(test::characterState());
    const wos::ObjectID crate = create(test::physicalState());
    FakePhysics physics;
    world.setPhysics(&physics);
    EXPECT_EQ(physics.added, 2) << "существующие объекты физика получает сразу";

    create(test::staticState());
    EXPECT_EQ(physics.added, 3);
    EXPECT_EQ(physics.steps, 0);

    play();
    EXPECT_EQ(physics.started, 1);
    world.frame(kStep);
    EXPECT_EQ(physics.steps, 1);
    EXPECT_DOUBLE_EQ(physics.lastStep, kStep);
    pause();
    EXPECT_EQ(physics.paused, 1);
    ASSERT_TRUE(world.destroy(crate));
    EXPECT_EQ(physics.removing, 1) << "в Edit/Pause тела снимаются сразу";
    auto resumed = world.resume();
    ASSERT_TRUE(resumed) << resumed.error().text();
    EXPECT_EQ(physics.started, 2) << "Resume: изменённые тела синхронизируются";

    world.queueDestroy(character);
    EXPECT_EQ(physics.removing, 1) << "до границы шага тело живо";
    world.frame(kStep);
    EXPECT_EQ(physics.removing, 2) << "в Simulation — на границе подшага";
    stop();
    EXPECT_EQ(physics.stopped, 1);
    EXPECT_EQ(physics.added, 5) << "Stop воссоздаёт тела восстановленных объектов (3 + character + crate)";
}

TEST_F(WorldFixture, SimulationAppliesDamageAndSpawnsAtStepBoundary)
{
    const wos::ObjectID character = create(test::characterState());
    const wos::ObjectID crate = create(test::physicalState());
    std::vector<wos::DeathEvent> deaths;
    world.setDeathHandler([&](const wos::DeathEvent& event) { deaths.push_back(event); });
    play();

    world.queueDamage(damage(character, 1000.0));
    world.queueDamage(damage(crate, 1000.0));
    world.queueSpawn(test::staticState("Spawned"));
    EXPECT_EQ(world.objectCount(), 2u) << "до подшага ничего не меняется";
    EXPECT_TRUE(deaths.empty());

    world.frame(kStep);
    EXPECT_EQ(world.objectCount(), 2u) << "персонаж (Remain) и новый статик";
    EXPECT_FALSE(world.findAs<wos::Character>(character)->isAlive());
    EXPECT_EQ(world.find(crate), nullptr);
    EXPECT_EQ(world.pendingSpawns(), 0u);
    EXPECT_EQ(world.pendingDestroys(), 0u);
    ASSERT_EQ(deaths.size(), 1u);
    EXPECT_EQ(deaths[0].character, character);
    EXPECT_EQ(world.findAs<wos::Character>(character)->behaviour.state, wos::BehaviourState::Dead);
}

TEST_F(WorldFixture, DeadCharacterIsNotUpdatedByController)
{
    wos::ObjectState state = test::characterState();
    state.character.controllerKind = wos::ControllerKind::Script;
    const wos::ObjectID character = create(state);
    wos::Character* scripted = world.findAs<wos::Character>(character);
    ASSERT_NE(scripted, nullptr);
    auto* script = dynamic_cast<wos::ScriptController*>(&scripted->controller());
    ASSERT_NE(script, nullptr);
    wos::ScriptController::Key key;
    key.time = 0.0;
    key.command.moveDirection = osg::Vec3d(1.0, 0.0, 0.0);
    key.command.gait = wos::Gait::Run;
    script->setScript({key});

    play();
    world.frame(kStep);
    EXPECT_EQ(scripted->behaviour.state, wos::BehaviourState::Moving);
    EXPECT_EQ(scripted->behaviour.command.gait, wos::Gait::Run);

    world.queueDamage(damage(character, 1000.0));
    world.frame(kStep);
    ASSERT_FALSE(scripted->isAlive());
    world.frame(kStep);
    EXPECT_EQ(scripted->behaviour.state, wos::BehaviourState::Dead);
    EXPECT_EQ(scripted->behaviour.command, wos::CharacterCommand{}) << "состояние жизни и источник управления независимы";
}

TEST_F(WorldFixture, TimingIsEditableOutsideSimulation)
{
    wos::World::Timing timing = world.timing();
    timing.fixedTimestep = 0.01;
    timing.maxSubsteps = 2;
    ASSERT_TRUE(world.setTiming(timing));
    create(test::characterState());
    play();
    world.frame(1.0);
    EXPECT_EQ(world.stepCount(), 2u) << "0.01 с шаг, не более двух подшагов";

    wos::World::Timing bad = timing;
    bad.fixedTimestep = 0.0;
    auto rejected = world.setTiming(bad);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, wos::ErrorCode::WrongMode);
    EXPECT_EQ(world.timing().fixedTimestep, 0.01);
}

TEST_F(WorldFixture, RenameValidatesAndMarksDirty)
{
    const wos::ObjectID character = create(test::characterState());
    ASSERT_TRUE(world.rename(character, "Hero"));
    EXPECT_EQ(world.find(character)->name(), "Hero");
    EXPECT_FALSE(world.rename(character, "")) << "пустое имя";
    EXPECT_FALSE(world.rename(wos::ObjectID::of(1000), "X")) << "неизвестный объект";
    EXPECT_EQ(world.lastError().code, wos::ErrorCode::NotFound);
    EXPECT_FALSE(world.destroy(wos::ObjectID::of(1000)));
    EXPECT_EQ(world.find(character)->name(), "Hero");
}
