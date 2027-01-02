#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <type_traits>
#include <vector>

#include "wos/Controller.h"

// Контроллеры персонажа (Classes § 5.1): Player, Script, Hybrid и AI выдают команду
// кадра; контроллер заменяется без пересоздания Character; имена значений — для
// Scene File и GUI.

namespace
{
    std::unique_ptr<wos::WorldObject> makeCharacter()
    {
        auto object = wos::ObjectFactory::create(test::characterState());
        return std::move(*object);
    }

    constexpr double kStep = 1.0 / 60.0;

    bool near(const osg::Vec3d& a, const osg::Vec3d& b)
    {
        return (a - b).length() < 1e-12;
    }
}

TEST(Controllers, PlayerDirectionIsRelativeToHeading)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    wos::PlayerController player;
    wos::CharacterCommand command;

    // Оси проекта: 0 — вдоль +X, вправо — +Z. W — вперёд по взгляду.
    wos::PlayerInputFrame input;
    input.moveForward = true;
    input.gait = wos::Gait::Run;
    player.setInput(input);
    player.update(character, kStep, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(1.0, 0.0, 0.0)));
    EXPECT_EQ(command.gait, wos::Gait::Run);
    EXPECT_EQ(command.posture, wos::Posture::Stand);
    EXPECT_TRUE(command.moving());

    input = wos::PlayerInputFrame{};
    input.moveRight = true;
    player.setInput(input);
    player.update(character, kStep, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(0.0, 0.0, 1.0)));

    input = wos::PlayerInputFrame{};
    input.moveBack = true;
    player.setInput(input);
    player.update(character, kStep, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(-1.0, 0.0, 0.0)));

    // Взгляд на +Z: вперёд — +Z, вправо — −X.
    player.setHeading(std::numbers::pi / 2.0);
    input = wos::PlayerInputFrame{};
    input.moveForward = true;
    player.setInput(input);
    player.update(character, kStep, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(0.0, 0.0, 1.0)));

    input = wos::PlayerInputFrame{};
    input.moveRight = true;
    player.setInput(input);
    player.update(character, kStep, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(-1.0, 0.0, 0.0)));

    // Диагональ нормируется; без ввода — стоять. Взягляд вдоль +X: вперёд — +X,
    // влево — −Z.
    player.setHeading(0.0);
    input = wos::PlayerInputFrame{};
    input.moveForward = true;
    input.moveLeft = true;
    input.posture = wos::Posture::Crouch;
    player.setInput(input);
    player.update(character, kStep, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(std::sqrt(0.5), 0.0, -std::sqrt(0.5))));
    EXPECT_EQ(command.posture, wos::Posture::Crouch);

    player.setInput(wos::PlayerInputFrame{});
    player.update(character, kStep, command);
    EXPECT_EQ(command.moveDirection, osg::Vec3d(0.0, 0.0, 0.0));
    EXPECT_FALSE(command.moving());
}

TEST(Controllers, PlayerLookIsConsumedOnce)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    wos::PlayerController player;
    wos::PlayerInputFrame input;
    input.lookYaw = 0.1;
    input.lookPitch = -0.05;
    player.setInput(input);

    wos::CharacterCommand first;
    player.update(character, kStep, first);
    EXPECT_DOUBLE_EQ(first.lookYaw, 0.1);
    EXPECT_DOUBLE_EQ(first.lookPitch, -0.05);
    EXPECT_DOUBLE_EQ(player.heading(), 0.1);

    // Тот же ввод в следующем подшаге голову дальше не поворачивает.
    wos::CharacterCommand second;
    player.update(character, kStep, second);
    EXPECT_DOUBLE_EQ(second.lookYaw, 0.0);
    EXPECT_DOUBLE_EQ(player.heading(), 0.1);
}

TEST(Controllers, PlayerHeadingWrapsAndRoundTripsThroughState)
{
    wos::PlayerController player;
    player.setHeading(3.0 * std::numbers::pi);
    EXPECT_DOUBLE_EQ(player.heading(), std::numbers::pi);

    player.setHeading(-std::numbers::pi - 0.5);
    EXPECT_DOUBLE_EQ(player.heading(), std::numbers::pi - 0.5);

    player.setHeading(1.234);
    wos::ControllerState state;
    player.saveState(state);
    EXPECT_DOUBLE_EQ(state.heading, 1.234);

    wos::PlayerController restored;
    restored.restoreState(state);
    EXPECT_DOUBLE_EQ(restored.heading(), 1.234);
}

TEST(Controllers, ScriptIssuesKeyCommandsByTime)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    wos::ScriptController script;
    std::vector<wos::ScriptController::Key> keys(3);
    keys[0].time = 0.0;
    keys[0].command.moveDirection = osg::Vec3d(1.0, 0.0, 0.0);
    keys[0].command.gait = wos::Gait::Walk;
    keys[1].time = 1.0;
    keys[1].command.moveDirection = osg::Vec3d(0.0, 0.0, 1.0);
    keys[1].command.gait = wos::Gait::Sprint;
    keys[2].time = 2.0;                                     // стоять
    script.setScript(keys);                                 // задано не по порядку — сортируется
    EXPECT_EQ(script.script().size(), 3u);
    EXPECT_DOUBLE_EQ(script.duration(), 2.0);
    EXPECT_TRUE(script.active());

    wos::CharacterCommand command;
    script.update(character, 0.5, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(1.0, 0.0, 0.0)));
    EXPECT_EQ(command.gait, wos::Gait::Walk);

    script.update(character, 1.0, command);                 // t = 1.5
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(0.0, 0.0, 1.0)));
    EXPECT_EQ(command.gait, wos::Gait::Sprint);

    // Сценарий закончился: источник не активен, команда последнего ключа продолжает
    // выдаваться.
    script.update(character, 1.0, command);                 // t = 2.5
    EXPECT_FALSE(command.moving());
    EXPECT_FALSE(script.active());
    EXPECT_EQ(command.moveDirection, osg::Vec3d(0.0, 0.0, 0.0));

    // До первого ключа персонаж стоит; пустой сценарий не активен.
    script.restart();
    script.update(character, kStep, command);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(1.0, 0.0, 0.0)));
    wos::ScriptController empty;
    EXPECT_FALSE(empty.active());
    empty.update(character, kStep, command);
    EXPECT_EQ(command, wos::CharacterCommand{});

    wos::ControllerState state;
    script.update(character, 0.25, command);
    script.saveState(state);
    EXPECT_DOUBLE_EQ(state.time, 0.25 + kStep);
}

TEST(Controllers, HybridPrefersHighestPriorityActiveSource)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    wos::HybridController hybrid;

    auto player = std::make_unique<wos::PlayerController>();
    player->setInput(wos::PlayerInputFrame{});              // игрок стоит
    wos::PlayerController* playerPtr = player.get();
    hybrid.addSource(std::move(player), 5);

    auto ai = std::make_unique<wos::AIController>();
    wos::AIController* aiPtr = ai.get();
    hybrid.addSource(std::move(ai), 10);

    wos::CharacterCommand command;

    // AI без мозга не активен — управляет игрок.
    hybrid.update(character, kStep, command);
    EXPECT_EQ(hybrid.activeSource(), playerPtr);
    EXPECT_TRUE(hybrid.active());
    EXPECT_EQ(command, wos::CharacterCommand{});

    // С мозгом AI активен и имеет больший приоритет.
    aiPtr->setBrain([](wos::Character&, double, wos::CharacterCommand& out)
    {
        out.moveDirection = osg::Vec3d(0.0, 0.0, 1.0);
        out.gait = wos::Gait::Sprint;
    });
    hybrid.update(character, kStep, command);
    EXPECT_EQ(hybrid.activeSource(), aiPtr);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(0.0, 0.0, 1.0)));
    EXPECT_EQ(command.gait, wos::Gait::Sprint);
    EXPECT_EQ(hybrid.sourceCount(), 2u);
    EXPECT_EQ(hybrid.source(0), playerPtr);
    EXPECT_EQ(hybrid.source(1), aiPtr);
    EXPECT_EQ(hybrid.source(2), nullptr);
    EXPECT_EQ(hybrid.kind(), wos::ControllerKind::Hybrid);

    // Игрок выключен из выбора — источник тот же; активных нет — персонаж стоит.
    playerPtr->setActive(false);
    aiPtr->setBrain(nullptr);
    EXPECT_FALSE(hybrid.active());
    hybrid.update(character, kStep, command);
    EXPECT_EQ(hybrid.activeSource(), nullptr);
    EXPECT_EQ(command, wos::CharacterCommand{});
}

TEST(Controllers, HybridEqualPriorityTakesEarlierSource)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    wos::HybridController hybrid;

    auto first = std::make_unique<wos::AIController>();
    first->setBrain([](wos::Character&, double, wos::CharacterCommand& out) { out.lookPitch = 1.0; });
    wos::IController* firstPtr = first.get();
    hybrid.addSource(std::move(first), 1);

    auto second = std::make_unique<wos::AIController>();
    second->setBrain([](wos::Character&, double, wos::CharacterCommand& out) { out.lookPitch = 2.0; });
    hybrid.addSource(std::move(second), 1);

    wos::CharacterCommand command;
    hybrid.update(character, kStep, command);
    EXPECT_EQ(hybrid.activeSource(), firstPtr);
    EXPECT_DOUBLE_EQ(command.lookPitch, 1.0);
}

TEST(Controllers, AIIsActiveOnlyWithBrain)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    wos::AIController ai;
    EXPECT_EQ(ai.kind(), wos::ControllerKind::AI);
    EXPECT_FALSE(ai.active());

    wos::CharacterCommand command;
    command.gait = wos::Gait::Run;
    ai.update(character, kStep, command);
    EXPECT_EQ(command, wos::CharacterCommand{}) << "без мозга команда сбрасывается";

    int calls = 0;
    ai.setBrain([&](wos::Character& target, double dt, wos::CharacterCommand& out)
    {
        ++calls;
        EXPECT_EQ(&target, &character);
        EXPECT_DOUBLE_EQ(dt, kStep);
        out.moveDirection = osg::Vec3d(0.0, 0.0, -1.0);
    });
    EXPECT_TRUE(ai.active());
    ai.update(character, kStep, command);
    EXPECT_EQ(calls, 1);
    EXPECT_TRUE(near(command.moveDirection, osg::Vec3d(0.0, 0.0, -1.0)));
}

TEST(Controllers, CharacterReplacesControllerWithoutRecreation)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    ASSERT_EQ(character.controller().kind(), wos::ControllerKind::None);

    character.setController(std::make_unique<wos::PlayerController>());
    EXPECT_EQ(character.controller().kind(), wos::ControllerKind::Player);
    character.setController(std::make_unique<wos::ScriptController>());
    EXPECT_EQ(character.controller().kind(), wos::ControllerKind::Script);

    // Тот же объект Character (Classes § 12.2): заменён только контроллер.
    EXPECT_EQ(character.health.maxHealth, 100.0);
    character.setController(nullptr);
    EXPECT_EQ(character.controller().kind(), wos::ControllerKind::None);

    // Новый IdleController со свежим состоянием (адрес может совпасть с прежним:
    // память переиспользуется, поэтому указатели не сравниваются).
    wos::ControllerState state;
    character.controller().saveState(state);
    EXPECT_EQ(state.heading, 0.0);
    EXPECT_EQ(state.time, 0.0);
}

TEST(Controllers, IdleAndCreateControllerByKind)
{
    auto object = makeCharacter();
    wos::Character& character = static_cast<wos::Character&>(*object);
    wos::CharacterCommand command;
    command.moveDirection = osg::Vec3d(1.0, 0.0, 0.0);

    wos::IdleController idle;
    idle.update(character, kStep, command);
    EXPECT_EQ(command, wos::CharacterCommand{});

    const wos::ControllerKind kinds[] = {wos::ControllerKind::None, wos::ControllerKind::Player,
                                         wos::ControllerKind::AI, wos::ControllerKind::Script,
                                         wos::ControllerKind::Hybrid};
    for (const wos::ControllerKind kind : kinds)
    {
        std::unique_ptr<wos::IController> controller = wos::createController(kind);
        ASSERT_NE(controller, nullptr);
        EXPECT_EQ(controller->kind(), kind) << wos::toString(kind);
    }
}

TEST(Controllers, EnumNamesRoundTrip)
{
    const auto roundTrip = [](const auto& value, auto parse)
    {
        using Value = std::decay_t<decltype(value)>;
        const std::string name = wos::toString(value);
        Value parsed = value;
        if constexpr (std::is_enum_v<Value>)
            parsed = static_cast<Value>(255);
        EXPECT_TRUE(parse(name, parsed)) << name;
        EXPECT_EQ(parsed, value) << name;
        EXPECT_FALSE(parse("No such value", parsed)) << name;
        EXPECT_EQ(parsed, value) << "при ошибке out не меняется";
    };

    for (int i = 0; i < 3; ++i) roundTrip(static_cast<wos::SceneMode>(i), wos::parseSceneMode);
    for (int i = 0; i < 4; ++i) roundTrip(static_cast<wos::ObjectCategory>(i), wos::parseObjectCategory);
    for (int i = 0; i < 2; ++i) roundTrip(static_cast<wos::LifeState>(i), wos::parseLifeState);
    for (int i = 0; i < 4; ++i) roundTrip(static_cast<wos::DeathPolicy>(i), wos::parseDeathPolicy);
    for (int i = 0; i < 4; ++i) roundTrip(static_cast<wos::DamageType>(i), wos::parseDamageType);
    for (int i = 0; i < 4; ++i) roundTrip(static_cast<wos::Gait>(i), wos::parseGait);
    for (int i = 0; i < 3; ++i) roundTrip(static_cast<wos::Posture>(i), wos::parsePosture);
    for (int i = 0; i < 5; ++i) roundTrip(static_cast<wos::ControllerKind>(i), wos::parseControllerKind);
    for (int i = 0; i < 3; ++i) roundTrip(static_cast<wos::CollisionShapeType>(i), wos::parseCollisionShapeType);

    EXPECT_STREQ(wos::toString(wos::ErrorCode::WrongMode), "WrongMode");
}
