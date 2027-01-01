#include "testUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <string>

// Реестр объектов (Classes § 4.3) и фабрика (Classes § 4.4): регистрация, уникальность
// ObjectID, поиск, снятие, перечисление по категориям; создание экземпляров по
// описанию, проверка ресурсов и компонентов, перезапись состояния (restore).

namespace
{
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
}

TEST(ObjectRegistry, AddFindRemoveAndEnumerateInCreationOrder)
{
    wos::ObjectRegistry registry;
    EXPECT_EQ(registry.count(), 0u);

    wos::WorldObject* character = test::registerObject(registry, test::characterState(), 7);
    wos::WorldObject* crate = test::registerObject(registry, test::physicalState(), 8);
    wos::WorldObject* ground = test::registerObject(registry, test::staticState(), 9);
    ASSERT_NE(character, nullptr);
    ASSERT_NE(crate, nullptr);
    ASSERT_NE(ground, nullptr);

    EXPECT_EQ(registry.count(), 3u);
    EXPECT_EQ(character->id(), wos::ObjectID::of(7));
    EXPECT_TRUE(registry.contains(wos::ObjectID::of(8)));
    EXPECT_EQ(registry.find(wos::ObjectID::of(9)), ground);
    EXPECT_EQ(registry.find(wos::ObjectID::of(10)), nullptr);

    // Перечисление — в порядке регистрации.
    std::vector<wos::WorldObject*> all;
    registry.enumerate(all);
    EXPECT_EQ(all, (std::vector<wos::WorldObject*>{character, crate, ground}));

    // По категории и по типу.
    std::vector<wos::WorldObject*> assets;
    registry.enumerate(wos::ObjectCategory::PhysicalAsset, assets);
    EXPECT_EQ(assets, (std::vector<wos::WorldObject*>{crate}));

    std::vector<wos::Character*> characters;
    registry.enumerate(characters);
    EXPECT_EQ(characters, (std::vector<wos::Character*>{static_cast<wos::Character*>(character)}));

    // Типизированный поиск.
    EXPECT_EQ(registry.findAs<wos::PhysicalAsset>(wos::ObjectID::of(8)),
              static_cast<wos::PhysicalAsset*>(crate));
    EXPECT_EQ(registry.findAs<wos::Character>(wos::ObjectID::of(8)), nullptr);

    // Снятие с регистрации: объект возвращается владельцу и исчезает из реестра.
    std::unique_ptr<wos::WorldObject> removed = registry.remove(wos::ObjectID::of(8));
    ASSERT_NE(removed, nullptr);
    EXPECT_EQ(removed.get(), crate);
    EXPECT_TRUE(crate->isPendingRemoval());
    EXPECT_EQ(registry.count(), 2u);
    EXPECT_FALSE(registry.contains(wos::ObjectID::of(8)));
    EXPECT_EQ(registry.remove(wos::ObjectID::of(8)), nullptr);
    EXPECT_EQ(registry.remove(wos::ObjectID::of(100)), nullptr);

    registry.enumerate(all);
    EXPECT_EQ(all, (std::vector<wos::WorldObject*>{character, ground}));

    registry.clear();
    EXPECT_EQ(registry.count(), 0u);
    EXPECT_EQ(registry.find(wos::ObjectID::of(7)), nullptr);
}

TEST(ObjectRegistry, RejectsDuplicateAndInvalidIdentifiers)
{
    wos::ObjectRegistry registry;
    ASSERT_NE(test::registerObject(registry, test::characterState(), 1), nullptr);

    // Тот же id — уникальность (Classes § 4.3); второй объект не регистрируется.
    auto second = wos::ObjectFactory::create(test::characterState("Character_02"));
    ASSERT_TRUE(second);
    auto duplicate = registry.add(std::move(*second), wos::ObjectID::of(1));
    ASSERT_FALSE(duplicate);
    EXPECT_EQ(duplicate.error().code, wos::ErrorCode::InvalidArgument);
    EXPECT_EQ(duplicate.error().object, wos::ObjectID::of(1));
    EXPECT_EQ(registry.count(), 1u);

    auto third = wos::ObjectFactory::create(test::characterState("Character_03"));
    ASSERT_TRUE(third);
    auto unassigned = registry.add(std::move(*third), wos::ObjectID::invalid());
    ASSERT_FALSE(unassigned);
    EXPECT_EQ(registry.count(), 1u);

    auto nothing = registry.add(nullptr, wos::ObjectID::of(5));
    ASSERT_FALSE(nothing);
}

TEST(ObjectFactory, CreatesEachCategoryWithItsComponents)
{
    {
        auto object = wos::ObjectFactory::create(test::characterState());
        ASSERT_TRUE(object) << object.error().text();
        EXPECT_EQ(object->get()->category(), wos::ObjectCategory::Character);
        EXPECT_STREQ(object->get()->typeName(), "Character");
        EXPECT_EQ(object->get()->name(), "Character_01");
        EXPECT_EQ(object->get()->resource(), "characters/hero");
        EXPECT_EQ(object->get()->lifecycleState(), wos::LifecycleState::Active);
        EXPECT_FALSE(object->get()->id().isValid());

        auto* character = dynamic_cast<wos::Character*>(object->get());
        ASSERT_NE(character, nullptr);
        EXPECT_TRUE(character->isAlive());
        EXPECT_EQ(character->controller().kind(), wos::ControllerKind::None);
        EXPECT_EQ(character->transform().position, osg::Vec3d(1.0, 0.0, 2.0));
    }
    {
        auto object = wos::ObjectFactory::create(test::physicalState());
        ASSERT_TRUE(object) << object.error().text();
        auto* asset = dynamic_cast<wos::PhysicalAsset*>(object->get());
        ASSERT_NE(asset, nullptr);
        EXPECT_EQ(asset->physics.mass, 20.0);
        EXPECT_EQ(asset->durability.currentDurability, 50.0);
        EXPECT_EQ(asset->collision.type, wos::CollisionShapeType::Box);
        EXPECT_STREQ(asset->typeName(), "PhysicalAsset");
    }
    {
        auto object = wos::ObjectFactory::create(test::staticState());
        ASSERT_TRUE(object) << object.error().text();
        auto* asset = dynamic_cast<wos::StaticAsset*>(object->get());
        ASSERT_NE(asset, nullptr);
        EXPECT_TRUE(asset->collidable);
        EXPECT_EQ(asset->collisions.shapes.size(), 1u);
        EXPECT_STREQ(asset->typeName(), "StaticAsset");
    }
    {
        auto object = wos::ObjectFactory::create(test::structuralState());
        ASSERT_TRUE(object) << object.error().text();
        auto* asset = dynamic_cast<wos::StructuralAsset*>(object->get());
        ASSERT_NE(asset, nullptr);
        // Единый объект: три фигуры — части одной коллизионной модели (Classes § 6.4).
        EXPECT_EQ(asset->collisions.shapes.size(), 3u);
        EXPECT_STREQ(asset->typeName(), "StructuralAsset");
    }
}

TEST(ObjectFactory, RejectsInvalidDescriptionsWithContext)
{
    const auto expectRejected = [](const wos::ObjectState& state, const char* fragment)
    {
        auto object = wos::ObjectFactory::create(state);
        ASSERT_FALSE(object) << state.name;
        EXPECT_EQ(object.error().code, wos::ErrorCode::InvalidArgument) << state.name;
        EXPECT_NE(object.error().message.find(fragment), std::string::npos) << object.error().text();
        EXPECT_EQ(object.error().resource, state.resource) << state.name;
    };

    wos::ObjectState state = test::characterState();
    state.name.clear();
    expectRejected(state, "name");

    state = test::characterState();
    state.resource.clear();
    expectRejected(state, "resource");

    state = test::characterState();
    state.transform.position = osg::Vec3d(kNaN, 0.0, 0.0);
    expectRejected(state, "position");

    state = test::characterState();
    state.transform.scale = osg::Vec3d(1.0, 0.0, 1.0);
    expectRejected(state, "scale");

    state = test::characterState();
    state.character.maxHealth = 0.0;
    expectRejected(state, "maxHealth");

    state = test::characterState();
    state.character.health = 150.0;
    expectRejected(state, "currentHealth");

    // Alive с нулевым здоровьем — несогласованное состояние.
    state = test::characterState();
    state.character.health = 0.0;
    state.character.life = wos::LifeState::Alive;
    expectRejected(state, "state");

    // Animation и Ragdoll не пишут позу одновременно (Engine_Logic § 5.1).
    state = test::characterState();
    state.character.animation.active = true;
    state.character.ragdoll.active = true;
    state.character.ragdoll.profile = "profiles/typeV_human.xml";
    expectRejected(state, "Animation");

    state = test::physicalState();
    state.physical.physics.mass = 0.0;
    expectRejected(state, "mass");

    state = test::physicalState();
    state.physical.physics.restitution = 1.5;
    expectRejected(state, "restitution");

    state = test::physicalState();
    state.physical.durability.maxDurability = -1.0;
    expectRejected(state, "maxDurability");

    state = test::physicalState();
    state.physical.collision.halfExtents = osg::Vec3d(0.3, 0.0, 0.3);
    expectRejected(state, "collision box");

    state = test::staticState();
    state.staticAsset.collidable = true;
    state.staticAsset.collisions.clear();
    expectRejected(state, "collidable");

    // Строению нужна коллизионная модель (Classes § 6.4).
    state = test::structuralState();
    state.structural.collisions.clear();
    expectRejected(state, "structural");
}

TEST(ObjectFactory, ApplyOverwritesStateAndKeepsControllerOfSameKind)
{
    wos::ObjectState state = test::characterState();
    state.character.controllerKind = wos::ControllerKind::Player;
    state.character.controller.heading = 0.75;
    state.character.deathPolicy = wos::DeathPolicy::Ragdoll;

    auto object = wos::ObjectFactory::create(state);
    ASSERT_TRUE(object) << object.error().text();
    auto* character = dynamic_cast<wos::Character*>(object->get());
    ASSERT_NE(character, nullptr);
    ASSERT_EQ(character->controller().kind(), wos::ControllerKind::Player);
    auto* player = dynamic_cast<wos::PlayerController*>(&character->controller());
    ASSERT_NE(player, nullptr);
    EXPECT_DOUBLE_EQ(player->heading(), 0.75);

    // Тот же способ управления: экземпляр контроллера сохраняется (в нём может жить
    // состояние приложения), состояние — из описания.
    wos::ObjectState updated = character->capture();
    updated.name = "Renamed";
    updated.transform.position = osg::Vec3d(5.0, 0.0, 5.0);
    updated.character.controller.heading = -1.25;
    updated.character.health = 30.0;
    ASSERT_TRUE(wos::ObjectFactory::apply(*character, updated));
    EXPECT_EQ(&character->controller(), player);
    EXPECT_DOUBLE_EQ(player->heading(), -1.25);
    EXPECT_EQ(character->name(), "Renamed");
    EXPECT_EQ(character->transform().position, osg::Vec3d(5.0, 0.0, 5.0));
    EXPECT_EQ(character->health.currentHealth, 30.0);
    EXPECT_EQ(character->capture(), updated);

    // Другой способ управления — контроллер заменяется (Classes § 5.1).
    updated.character.controllerKind = wos::ControllerKind::Script;
    updated.character.controller.time = 2.5;
    ASSERT_TRUE(wos::ObjectFactory::apply(*character, updated));
    EXPECT_EQ(character->controller().kind(), wos::ControllerKind::Script);
    auto* script = dynamic_cast<wos::ScriptController*>(&character->controller());
    ASSERT_NE(script, nullptr);
    EXPECT_DOUBLE_EQ(script->time(), 2.5);

    // Dead-персонаж: поведение синхронизировано со здоровьем.
    updated.character.health = 0.0;
    updated.character.life = wos::LifeState::Dead;
    ASSERT_TRUE(wos::ObjectFactory::apply(*character, updated));
    EXPECT_FALSE(character->isAlive());
    EXPECT_EQ(character->behaviour.state, wos::BehaviourState::Dead);
}

TEST(ObjectFactory, ApplyRejectsCategoryMismatchAndInvalidStateWithoutChanges)
{
    auto object = wos::ObjectFactory::create(test::physicalState());
    ASSERT_TRUE(object) << object.error().text();

    wos::ObjectState other = test::characterState();
    auto mismatch = wos::ObjectFactory::apply(*object->get(), other);
    ASSERT_FALSE(mismatch);
    EXPECT_EQ(mismatch.error().code, wos::ErrorCode::InvalidArgument);

    wos::ObjectState invalid = object->get()->capture();
    const wos::ObjectState before = invalid;
    invalid.physical.physics.mass = kNaN;
    auto rejected = wos::ObjectFactory::apply(*object->get(), invalid);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(object->get()->capture(), before) << "объект не меняется при ошибке";
}

TEST(ObjectFactory, AvailableControllersListRealImplementationsOnly)
{
    const std::vector<wos::ControllerKind> kinds = wos::ObjectFactory::availableControllers();
    EXPECT_NE(std::find(kinds.begin(), kinds.end(), wos::ControllerKind::Player), kinds.end());
    EXPECT_NE(std::find(kinds.begin(), kinds.end(), wos::ControllerKind::Script), kinds.end());
    EXPECT_NE(std::find(kinds.begin(), kinds.end(), wos::ControllerKind::Hybrid), kinds.end());
    // AI без мозга и «нет контроллера» — не способ управления для GUI.
    EXPECT_EQ(std::find(kinds.begin(), kinds.end(), wos::ControllerKind::AI), kinds.end());
    EXPECT_EQ(std::find(kinds.begin(), kinds.end(), wos::ControllerKind::None), kinds.end());
}
