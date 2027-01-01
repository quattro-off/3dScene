#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <limits>
#include <string>

// Scene File (Classes § 9; Engine_Logic § 3, § 7): XML-сериализация состояния,
// атомарное сохранение, загрузка без частичной замены мира, Save в Pause — полное
// состояние, обновление baseline.

namespace
{
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    constexpr double kStep = 1.0 / 60.0;

    wos::SceneState sampleScene()
    {
        wos::SceneState scene;
        scene.floorHeight = 1.5;

        wos::ObjectState hero = test::characterState("Hero");
        hero.id = wos::ObjectID::of(1);
        hero.transform.rotation = test::rot('y', 0.5);
        hero.transform.scale = osg::Vec3d(1.1, 1.2, 1.3);
        hero.character.controllerKind = wos::ControllerKind::Script;
        hero.character.controller.time = 1.25;
        hero.character.controller.heading = -0.75;
        hero.character.health = 65.5;
        hero.character.deathPolicy = wos::DeathPolicy::Ragdoll;
        hero.character.model = "models/hero.model";
        hero.character.skeleton = "animations/skeleton.xml";
        hero.character.animation.clip = "Walk_F_Loop";
        hero.character.animation.time = 0.375;
        hero.character.animation.playing = true;
        hero.character.animation.active = true;

        wos::ObjectState crate = test::physicalState("Crate");
        crate.id = wos::ObjectID::of(2);
        crate.physical.physics.linearVelocity = osg::Vec3d(1.5, -2.25, 3.125);
        crate.physical.physics.angularVelocity = osg::Vec3d(0.1, 0.2, -0.3);
        crate.physical.durability.currentDurability = 17.5;
        crate.physical.collision = wos::CollisionShape::capsule(0.4, 0.25, osg::Vec3d(0.0, 0.1, 0.0));
        crate.physical.collision.rotation = test::rot('z', 0.3);

        wos::ObjectState ground = test::staticState("Ground");
        ground.id = wos::ObjectID::of(3);

        wos::ObjectState hangar = test::structuralState("Hangar");
        hangar.id = wos::ObjectID::of(4);

        scene.objects = {hero, crate, ground, hangar};
        return scene;
    }

    wos::DamageEvent damage(wos::ObjectID target, double amount)
    {
        wos::DamageEvent event;
        event.target = target;
        event.amount = amount;
        return event;
    }
}

TEST(SceneFile, RoundTripAllCategories)
{
    const wos::SceneState sample = sampleScene();
    auto text = wos::serializeSceneState(sample);
    ASSERT_TRUE(text) << text.error().text();

    auto parsed = wos::parseSceneState(*text, "memory");
    ASSERT_TRUE(parsed) << parsed.error().text();
    EXPECT_EQ(*parsed, sample);

    // Отдельно — величины, чувствительные к точности записи.
    ASSERT_EQ(parsed->objects.size(), 4u);
    EXPECT_DOUBLE_EQ(parsed->objects[0].character.health, 65.5);
    EXPECT_DOUBLE_EQ(parsed->objects[1].physical.physics.linearVelocity.z, 3.125);
    EXPECT_TRUE(test::sameRotation(parsed->objects[1].physical.collision.rotation, test::rot('z', 0.3)));
    EXPECT_EQ(parsed->objects[1].physical.collision.type, wos::CollisionShapeType::Capsule);
    EXPECT_EQ(parsed->objects[3].structural.collisions.size(), 3u);
    EXPECT_STREQ(wos::toString(parsed->objects[3].category), "StructuralAsset");
}

TEST(SceneFile, TextCarriesFormatVersionAndSections)
{
    auto text = wos::serializeSceneState(sampleScene());
    ASSERT_TRUE(text) << text.error().text();
    EXPECT_NE(text->find("format=\"1\""), std::string::npos);
    EXPECT_NE(text->find("floor_height=\"1.5\""), std::string::npos);
    EXPECT_NE(text->find("<transform"), std::string::npos);
    EXPECT_NE(text->find("<character"), std::string::npos);
    EXPECT_NE(text->find("<physical"), std::string::npos);
    EXPECT_NE(text->find("<static"), std::string::npos);
    EXPECT_NE(text->find("<structural"), std::string::npos);
    EXPECT_NE(text->find("<controller"), std::string::npos);
    EXPECT_NE(text->find("<motion"), std::string::npos);
    EXPECT_NE(text->find("<animation"), std::string::npos);
    EXPECT_NE(text->find("<ragdoll"), std::string::npos);
    EXPECT_NE(text->find("type=\"StructuralAsset\""), std::string::npos);
    EXPECT_NE(text->find("deathPolicy=\"Ragdoll\""), std::string::npos);
    EXPECT_NE(text->find("controller=\"Script\""), std::string::npos);
}

TEST(SceneFile, ParseRejectsWrongVersion)
{
    auto text = wos::serializeSceneState(sampleScene());
    ASSERT_TRUE(text);
    const size_t position = text->find("format=\"1\"");
    ASSERT_NE(position, std::string::npos);
    text->replace(position, 10, "format=\"2\"");

    auto parsed = wos::parseSceneState(*text, "memory");
    ASSERT_FALSE(parsed);
    EXPECT_EQ(parsed.error().code, wos::ErrorCode::BadFormat);
    EXPECT_NE(parsed.error().message.find("версия"), std::string::npos) << parsed.error().text();
    EXPECT_NE(parsed.error().message.find("memory"), std::string::npos) << "контекст — источник";
}

TEST(SceneFile, ParseRejectsMalformedXmlAndMissingRoot)
{
    auto broken = wos::parseSceneState("<scene format=\"1\"><object>", "broken.xml");
    ASSERT_FALSE(broken);
    EXPECT_EQ(broken.error().code, wos::ErrorCode::BadFormat);
    EXPECT_NE(broken.error().message.find("XML"), std::string::npos) << broken.error().text();

    auto empty = wos::parseSceneState("<world/>");
    ASSERT_FALSE(empty);
    EXPECT_NE(empty.error().message.find("scene"), std::string::npos) << empty.error().text();

    auto noVersion = wos::parseSceneState("<scene floor_height=\"0\"/>");
    ASSERT_FALSE(noVersion);
    EXPECT_NE(noVersion.error().message.find("format"), std::string::npos) << noVersion.error().text();
}

TEST(SceneFile, ParseRejectsDuplicateIdsUnknownCategoryAndBadNumbers)
{
    const char* duplicate =
        "<scene format=\"1\" floor_height=\"0\">"
        "<object id=\"1\" name=\"A\" type=\"StaticAsset\" resource=\"a\">"
        "<transform/><static collidable=\"false\"/></object>"
        "<object id=\"1\" name=\"B\" type=\"StaticAsset\" resource=\"b\">"
        "<transform/><static collidable=\"false\"/></object>"
        "</scene>";
    auto parsed = wos::parseSceneState(duplicate, "dup.xml");
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().message.find("dup.xml(1)"), std::string::npos) << parsed.error().text();
    EXPECT_NE(parsed.error().message.find("повторяющийся"), std::string::npos) << parsed.error().text();

    const char* unknown =
        "<scene format=\"1\" floor_height=\"0\">"
        "<object id=\"1\" name=\"A\" type=\"Vehicle\" resource=\"a\"><transform/><static/></object>"
        "</scene>";
    parsed = wos::parseSceneState(unknown);
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().message.find("Vehicle"), std::string::npos) << parsed.error().text();

    const char* badNumber =
        "<scene format=\"1\" floor_height=\"0\">"
        "<object id=\"1\" name=\"A\" type=\"Character\" resource=\"a\">"
        "<transform position=\"1 2\"/>"
        "<character maxHealth=\"100\" health=\"many\" deathPolicy=\"Remain\" controller=\"Player\"/>"
        "</object></scene>";
    parsed = wos::parseSceneState(badNumber, "bad.xml");
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().message.find("position"), std::string::npos) << parsed.error().text();

    const char* badId =
        "<scene format=\"1\" floor_height=\"0\">"
        "<object id=\"0\" name=\"A\" type=\"Character\" resource=\"a\">"
        "<transform/><character maxHealth=\"100\" health=\"100\" deathPolicy=\"Remain\" controller=\"Player\"/>"
        "</object></scene>";
    parsed = wos::parseSceneState(badId);
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().message.find("id"), std::string::npos) << parsed.error().text();
}

TEST(SceneFile, ParseRejectsObjectsWithoutRequiredSections)
{
    // Нет <transform>.
    const char* noTransform =
        "<scene format=\"1\" floor_height=\"0\">"
        "<object id=\"1\" name=\"A\" type=\"Character\" resource=\"a\">"
        "<character maxHealth=\"100\" health=\"100\" deathPolicy=\"Remain\" controller=\"Player\"/>"
        "</object></scene>";
    auto parsed = wos::parseSceneState(noTransform);
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().message.find("transform"), std::string::npos) << parsed.error().text();

    // Нет секции категории.
    const char* noSection =
        "<scene format=\"1\" floor_height=\"0\">"
        "<object id=\"1\" name=\"A\" type=\"PhysicalAsset\" resource=\"a\">"
        "<transform/></object></scene>";
    parsed = wos::parseSceneState(noSection);
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().message.find("<physical>"), std::string::npos) << parsed.error().text();

    // PhysicalAsset без коллизии.
    const char* noCollision =
        "<scene format=\"1\" floor_height=\"0\">"
        "<object id=\"1\" name=\"A\" type=\"PhysicalAsset\" resource=\"a\"><transform/>"
        "<physical mass=\"1\" maxDurability=\"10\" durability=\"10\"/></object></scene>";
    parsed = wos::parseSceneState(noCollision);
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().message.find("<collision>"), std::string::npos) << parsed.error().text();
}

TEST(SceneFile, OptionalAttributesTakeDefaults)
{
    const char* minimal =
        "<scene format=\"1\">"
        "<object id=\"5\" name=\"A\" type=\"Character\" resource=\"a\">"
        "<transform/>"
        "<character maxHealth=\"100\" health=\"100\" deathPolicy=\"Remain\" controller=\"Player\"/>"
        "</object>"
        "<object id=\"6\" name=\"B\" type=\"PhysicalAsset\" resource=\"b\"><transform/>"
        "<physical mass=\"2\" maxDurability=\"10\" durability=\"10\">"
        "<collision shape=\"Sphere\" radius=\"0.5\"/></physical></object>"
        "</scene>";
    auto parsed = wos::parseSceneState(minimal);
    ASSERT_TRUE(parsed) << parsed.error().text();
    ASSERT_EQ(parsed->objects.size(), 2u);
    EXPECT_DOUBLE_EQ(parsed->floorHeight, 0.0);
    EXPECT_EQ(parsed->objects[0].transform, wos::Transform{});
    EXPECT_DOUBLE_EQ(parsed->objects[0].character.controller.heading, 0.0);
    EXPECT_FALSE(parsed->objects[0].character.animation.active);
    EXPECT_EQ(parsed->objects[1].physical.collision.type, wos::CollisionShapeType::Sphere);
    EXPECT_DOUBLE_EQ(parsed->objects[1].physical.physics.friction, 0.5);
    EXPECT_EQ(parsed->objects[1].physical.physics.linearVelocity, osg::Vec3d(0.0, 0.0, 0.0));

    // Семантика проверяется при построении объектов: StructuralAsset без фигур
    // читается, но фабрика его отклоняет.
    const char* emptyStructural =
        "<scene format=\"1\">"
        "<object id=\"7\" name=\"C\" type=\"StructuralAsset\" resource=\"c\">"
        "<transform/><structural/></object></scene>";
    parsed = wos::parseSceneState(emptyStructural);
    ASSERT_TRUE(parsed) << parsed.error().text();
    auto object = wos::ObjectFactory::create(parsed->objects[0]);
    ASSERT_FALSE(object);
}

TEST(SceneFile, SerializeRejectsInvalidState)
{
    wos::SceneState scene = sampleScene();
    scene.objects[0].character.health = kNaN;
    auto text = wos::serializeSceneState(scene);
    ASSERT_FALSE(text);
    EXPECT_EQ(text.error().code, wos::ErrorCode::InvalidArgument);
    EXPECT_EQ(text.error().resource, "characters/hero");

    scene = sampleScene();
    scene.floorHeight = kNaN;
    EXPECT_FALSE(wos::serializeSceneState(scene));
}

TEST(SceneFile, SaveWritesAtomicallyAndLoadsBack)
{
    test::TempFile file;
    const std::string temporary = file.path() + ".tmp";
    const wos::SceneState sample = sampleScene();

    ASSERT_TRUE(wos::saveSceneFile(file.path(), sample)) << "первая запись";
    EXPECT_TRUE(std::filesystem::exists(file.path()));
    EXPECT_FALSE(std::filesystem::exists(temporary)) << "временный файл заменён";

    auto loaded = wos::loadSceneFile(file.path());
    ASSERT_TRUE(loaded) << loaded.error().text();
    EXPECT_EQ(*loaded, sample);

    // Повторная запись поверх существующего файла.
    wos::SceneState other = sample;
    other.floorHeight = -3.25;
    other.objects.resize(2);
    ASSERT_TRUE(wos::saveSceneFile(file.path(), other));
    EXPECT_FALSE(std::filesystem::exists(temporary));
    loaded = wos::loadSceneFile(file.path());
    ASSERT_TRUE(loaded) << loaded.error().text();
    EXPECT_EQ(*loaded, other);

    // Текст файла — XML с объявлением и корнем <scene>.
    const std::string text = test::readText(file.path());
    EXPECT_NE(text.find("<?xml"), std::string::npos);
    EXPECT_NE(text.find("<scene format=\"1\""), std::string::npos);
}

TEST(SceneFile, SaveFailureLeavesPreviousFileIntact)
{
    test::TempFile file;
    const wos::SceneState sample = sampleScene();
    ASSERT_TRUE(wos::saveSceneFile(file.path(), sample));
    const std::string before = test::readText(file.path());

    // Некорректное состояние не записывается (Engine_Logic § 7.3: прежний файл цел).
    wos::SceneState broken = sample;
    broken.objects[1].physical.physics.mass = kNaN;
    auto refused = wos::saveSceneFile(file.path(), broken);
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().code, wos::ErrorCode::InvalidArgument);
    EXPECT_EQ(test::readText(file.path()), before);
    EXPECT_FALSE(std::filesystem::exists(file.path() + ".tmp"));

    // Недоступный каталог — ошибка записи, а не порча.
    const std::string nowhere = (std::filesystem::temp_directory_path() / "scene3d_wos_no_such_dir" / "scene.xml").string();
    auto failed = wos::saveSceneFile(nowhere, sample);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, wos::ErrorCode::IoFailure);
    EXPECT_EQ(failed.error().resource, nowhere);
    EXPECT_EQ(test::readText(file.path()), before);
}

TEST(SceneFile, LoadMissingAndUnreadableFilesFail)
{
    auto missing = wos::loadSceneFile("no/such/scene.xml");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, wos::ErrorCode::BadFormat);
    EXPECT_EQ(missing.error().resource, "no/such/scene.xml");

    test::TempFile file;
    test::writeText(file.path(), "<scene format=\"1\"><object");
    auto malformed = wos::loadSceneFile(file.path());
    ASSERT_FALSE(malformed);
    EXPECT_EQ(malformed.error().code, wos::ErrorCode::BadFormat);
    EXPECT_NE(malformed.error().message.find(file.path()), std::string::npos) << malformed.error().text();
}

TEST(World, SaveLoadCyclePreservesStateAndBaseline)
{
    wos::World world;
    ASSERT_TRUE(world.setFloorHeight(1.5));
    std::vector<wos::ObjectID> ids;
    for (const wos::ObjectState& state : {test::characterState("Hero"), test::physicalState("Crate"),
                                          test::staticState("Ground"), test::structuralState("Hangar")})
    {
        auto id = world.create(state);
        ASSERT_TRUE(id) << id.error().text();
        ids.push_back(*id);
    }
    const wos::SceneState saved = world.capture();
    EXPECT_TRUE(world.isDirty());

    test::TempFile file;
    auto stored = world.save(file.path());
    ASSERT_TRUE(stored) << stored.error().text();
    EXPECT_FALSE(world.isDirty()) << "после записи индикатор сбрасывается";
    EXPECT_EQ(world.scenePath(), file.path());
    EXPECT_TRUE(world.hasBaseline());
    EXPECT_EQ(world.baseline(), saved) << "baseline заменён снимком сохранённого состояния";

    // Другой мир: загрузка даёт то же состояние с теми же ObjectID.
    wos::World other;
    auto loaded = other.load(file.path());
    ASSERT_TRUE(loaded) << loaded.error().text();
    EXPECT_EQ(other.capture(), saved);
    EXPECT_EQ(other.mode(), wos::SceneMode::Edit);
    EXPECT_FALSE(other.isDirty());
    EXPECT_TRUE(other.hasBaseline());
    EXPECT_EQ(other.scenePath(), file.path());
    for (size_t index = 0; index < ids.size(); ++index)
        EXPECT_NE(other.find(ids[index]), nullptr) << index;

    // Новые объекты не получают id загруженных.
    auto fresh = other.create(test::staticState("Fresh"));
    ASSERT_TRUE(fresh);
    EXPECT_GT(fresh->value, ids.back().value);

    // В Simulation сохранение недоступно (Engine_Logic § 2).
    ASSERT_TRUE(other.play());
    auto forbidden = other.save(file.path());
    ASSERT_FALSE(forbidden);
    EXPECT_EQ(forbidden.error().code, wos::ErrorCode::WrongMode);
}

TEST(World, LoadFailureKeepsCurrentWorld)
{
    wos::World world;
    auto id = world.create(test::characterState("Hero"));
    ASSERT_TRUE(id);
    const wos::SceneState before = world.capture();

    auto missing = world.load("no/such/scene.xml");
    ASSERT_FALSE(missing);
    EXPECT_EQ(world.capture(), before);
    EXPECT_EQ(world.mode(), wos::SceneMode::Edit);
    EXPECT_FALSE(world.hasBaseline());

    // Файл с некорректным объектом: сцена не заменяется частично (Engine_Logic § 3).
    test::TempFile file;
    const std::string text =
        "<scene format=\"1\" floor_height=\"9\">"
        "<object id=\"1\" name=\"X\" type=\"Character\" resource=\"x\">"
        "<transform/><character maxHealth=\"0\" health=\"0\" deathPolicy=\"Remain\" controller=\"Player\"/>"
        "</object></scene>";
    test::writeText(file.path(), text);
    auto invalid = world.load(file.path());
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, wos::ErrorCode::InvalidArgument);
    EXPECT_EQ(world.capture(), before) << "текущая сцена не заменяется";
    EXPECT_DOUBLE_EQ(world.floorHeight(), 0.0);
    EXPECT_TRUE(world.scenePath().empty());
}

TEST(World, SaveFailureKeepsBaselineAndDirtyFlag)
{
    wos::World world;
    auto hero = world.create(test::characterState("Hero"));
    ASSERT_TRUE(hero);
    test::TempFile file;
    ASSERT_TRUE(world.save(file.path()));
    const wos::SceneState baseline = world.baseline();
    ASSERT_FALSE(world.isDirty());

    auto crate = world.create(test::physicalState("Crate"));
    ASSERT_TRUE(crate);
    ASSERT_TRUE(world.isDirty());

    // Ошибка записи: пользователь остаётся в текущем режиме, baseline не меняется.
    const std::string nowhere = (std::filesystem::temp_directory_path() / "scene3d_wos_no_such_dir" / "scene.xml").string();
    auto failed = world.save(nowhere);
    ASSERT_FALSE(failed);
    EXPECT_EQ(world.baseline(), baseline);
    EXPECT_TRUE(world.isDirty());
    EXPECT_EQ(world.scenePath(), file.path());
    EXPECT_EQ(world.lastError().resource, nowhere);

    // Stop после Play возвращает к последнему успешному Save, а не к неудачной попытке.
    ASSERT_TRUE(world.play());
    ASSERT_TRUE(world.stop());
    EXPECT_EQ(world.find(*crate), nullptr);
    EXPECT_NE(world.find(*hero), nullptr);
    EXPECT_FALSE(world.isDirty());
}

TEST(World, ResetCreatesCleanNewScene)
{
    wos::World world;
    auto hero = world.create(test::characterState("Hero"));
    ASSERT_TRUE(hero);
    ASSERT_TRUE(world.play());
    ASSERT_TRUE(world.pause());

    // Новая сцена из стартового состояния: прежние объекты уходят, id — из состояния.
    wos::SceneState fresh;
    fresh.floorHeight = 1.0;
    wos::ObjectState player = test::characterState("Player");
    player.id = wos::ObjectID::of(50);
    fresh.objects.push_back(player);
    auto reset = world.reset(fresh);
    ASSERT_TRUE(reset) << reset.error().text();
    EXPECT_EQ(world.mode(), wos::SceneMode::Edit);
    EXPECT_EQ(world.objectCount(), 1u);
    EXPECT_EQ(world.find(*hero), nullptr);
    EXPECT_NE(world.findAs<wos::Character>(wos::ObjectID::of(50)), nullptr);
    EXPECT_DOUBLE_EQ(world.floorHeight(), 1.0);
    EXPECT_FALSE(world.hasBaseline());
    EXPECT_TRUE(world.scenePath().empty());
    EXPECT_FALSE(world.isDirty()) << "новая сцена не считается изменённой";
    EXPECT_EQ(world.stepCount(), 0u);

    // Новые объекты не переиспользуют id состояния.
    auto next = world.create(test::physicalState("Crate"));
    ASSERT_TRUE(next);
    EXPECT_GT(next->value, 50u);

    // Пустая сцена без аргумента; некорректное состояние меня оставляет прежней.
    ASSERT_TRUE(world.reset());
    EXPECT_EQ(world.objectCount(), 0u);
    EXPECT_DOUBLE_EQ(world.floorHeight(), 0.0);
    ASSERT_TRUE(world.create(test::staticState("Ground")));
    wos::SceneState broken;
    broken.objects.push_back(test::characterState("Bad"));
    broken.objects[0].character.health = kNaN;
    ASSERT_FALSE(world.reset(broken));
    EXPECT_EQ(world.objectCount(), 1u);
    EXPECT_NE(world.findAs<wos::StaticAsset>(wos::ObjectID::of(next->value + 1)), nullptr);
}

TEST(World, PauseSaveStoresFullStateAndStopRestoresIt)
{
    wos::World world;
    auto hero = world.create(test::characterState("Hero"));
    auto crate = world.create(test::physicalState("Crate"));
    ASSERT_TRUE(hero);
    ASSERT_TRUE(crate);

    // Моделирование: персонаж ранен.
    ASSERT_TRUE(world.play());
    world.queueDamage(damage(*hero, 30.0));
    world.frame(kStep);
    ASSERT_EQ(world.findAs<wos::Character>(*hero)->health.currentHealth, 70.0);
    ASSERT_TRUE(world.pause());

    // Save в Pause — полное текущее состояние, включая результаты моделирования (§ 7.2).
    test::TempFile file;
    auto saved = world.save(file.path());
    ASSERT_TRUE(saved) << saved.error().text();
    EXPECT_EQ(world.baseline().objects[0].character.health, 70.0);
    EXPECT_FALSE(world.isDirty());

    // Дальнейшие правки в Pause.
    wos::ObjectState wounded = world.find(*hero)->capture();
    wounded.character.health = 0.0;
    wounded.character.life = wos::LifeState::Dead;
    ASSERT_TRUE(world.setObjectState(*hero, wounded));
    ASSERT_TRUE(world.destroy(*crate));
    EXPECT_FALSE(world.findAs<wos::Character>(*hero)->isAlive());

    // Stop восстанавливает именно сохранённое в Pause состояние (GUI § 14.4).
    ASSERT_TRUE(world.stop());
    EXPECT_EQ(world.mode(), wos::SceneMode::Edit);
    EXPECT_TRUE(world.findAs<wos::Character>(*hero)->isAlive());
    EXPECT_EQ(world.findAs<wos::Character>(*hero)->health.currentHealth, 70.0);
    EXPECT_NE(world.find(*crate), nullptr) << "удалённый после Save восстановлен";
    EXPECT_FALSE(world.isDirty());

    // Файл хранит то же: здоровье 70, скорости — динамика.
    wos::World fresh;
    ASSERT_TRUE(fresh.load(file.path()));
    const wos::Character* loaded = fresh.findAs<wos::Character>(*hero);
    ASSERT_NE(loaded, nullptr);
    EXPECT_EQ(loaded->health.currentHealth, 70.0);
    EXPECT_TRUE(loaded->isAlive());
}
