#include "testUtils.h"

#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <vector>

#include "wos/DamageSystem.h"

// DamageSystem (Classes § 7, § 12.8, § 12.9): урон различает Health Character и
// Durability PhysicalAsset; смерть формируется однократно и не связывает систему с
// Animation/Ragdoll напрямую; удаление — через безопасную очередь.

namespace
{
    const double kNaN = std::numeric_limits<double>::quiet_NaN();

    struct Fixture
    {
        wos::ObjectRegistry registry;
        wos::DamageSystem damage;
        std::vector<wos::DeathEvent> deaths;
        std::vector<wos::ObjectID> removals;

        wos::WorldObject* add(const wos::ObjectState& state, uint64_t id)
        {
            return test::registerObject(registry, state, id);
        }

        std::vector<wos::DamageResult> process()
        {
            return damage.process(registry, [this](wos::ObjectID id) { removals.push_back(id); });
        }
    };

    wos::DamageEvent hit(wos::ObjectID target, double amount)
    {
        wos::DamageEvent event;
        event.target = target;
        event.amount = amount;
        event.source = wos::ObjectID::of(999);
        event.type = wos::DamageType::Kinetic;
        return event;
    }
}

TEST(DamageSystem, KillEmitsDeathEventExactlyOnce)
{
    Fixture fixture;
    wos::WorldObject* character = fixture.add(test::characterState(), 1);
    ASSERT_NE(character, nullptr);
    const wos::ObjectID id = character->id();
    fixture.damage.setDeathHandler([&](const wos::DeathEvent& event) { fixture.deaths.push_back(event); });

    fixture.damage.queue(hit(id, 60.0));
    std::vector<wos::DamageResult> results = fixture.process();
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].outcome, wos::DamageOutcome::Applied);
    EXPECT_EQ(results[0].applied, 60.0);
    EXPECT_EQ(static_cast<wos::Character*>(character)->health.currentHealth, 40.0);
    EXPECT_TRUE(fixture.deaths.empty());
    EXPECT_EQ(fixture.damage.pendingCount(), 0u);

    // Добивание: смерть — однократно, событие — с источником, типом и политикой.
    fixture.damage.queue(hit(id, 60.0));
    results = fixture.process();
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].outcome, wos::DamageOutcome::Killed);
    EXPECT_EQ(results[0].applied, 40.0) << "снято не больше оставшегося здоровья";
    ASSERT_EQ(fixture.deaths.size(), 1u);
    EXPECT_EQ(fixture.deaths[0].character, id);
    EXPECT_EQ(fixture.deaths[0].source, wos::ObjectID::of(999));
    EXPECT_EQ(fixture.deaths[0].type, wos::DamageType::Kinetic);
    EXPECT_EQ(fixture.deaths[0].policy, wos::DeathPolicy::Remain);
    EXPECT_FALSE(static_cast<wos::Character*>(character)->isAlive());
    EXPECT_TRUE(fixture.removals.empty()) << "Remain: персонаж остаётся в мире";

    // Мёртвому больше не наносится.
    fixture.damage.queue(hit(id, 10.0));
    results = fixture.process();
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].outcome, wos::DamageOutcome::Ignored);
    EXPECT_EQ(fixture.deaths.size(), 1u);
}

TEST(DamageSystem, DeathPolicyRemoveRequestsRemovalOthersDoNot)
{
    Fixture fixture;
    wos::ObjectState state = test::characterState("Dead Walker");
    state.character.deathPolicy = wos::DeathPolicy::Remove;
    wos::WorldObject* removed = fixture.add(state, 1);
    state.name = "Ragdoll Walker";
    state.character.deathPolicy = wos::DeathPolicy::Ragdoll;
    wos::WorldObject* ragdoll = fixture.add(state, 2);
    state.name = "Animated Walker";
    state.character.deathPolicy = wos::DeathPolicy::Animation;
    wos::WorldObject* animated = fixture.add(state, 3);
    ASSERT_NE(removed, nullptr);
    ASSERT_NE(ragdoll, nullptr);
    ASSERT_NE(animated, nullptr);
    fixture.damage.setDeathHandler([&](const wos::DeathEvent& event) { fixture.deaths.push_back(event); });

    fixture.damage.queue(hit(removed->id(), 1000.0));
    fixture.damage.queue(hit(ragdoll->id(), 1000.0));
    fixture.damage.queue(hit(animated->id(), 1000.0));
    const std::vector<wos::DamageResult> results = fixture.process();

    ASSERT_EQ(results.size(), 3u);
    for (const wos::DamageResult& result : results)
        EXPECT_EQ(result.outcome, wos::DamageOutcome::Killed) << result.target.value;

    // Только Remove передаётся в очередь удаления; Ragdoll и Animation — через
    // слушателя, не через DamageSystem (Classes § 12.9).
    ASSERT_EQ(fixture.removals.size(), 1u);
    EXPECT_EQ(fixture.removals[0], removed->id());
    ASSERT_EQ(fixture.deaths.size(), 3u);
    EXPECT_EQ(fixture.deaths[1].policy, wos::DeathPolicy::Ragdoll);
    EXPECT_EQ(fixture.deaths[2].policy, wos::DeathPolicy::Animation);
    EXPECT_EQ(fixture.registry.count(), 3u) << "сама система объекты не удаляет";
}

TEST(DamageSystem, DurabilityZeroRequestsRemovalOnce)
{
    Fixture fixture;
    wos::WorldObject* crate = fixture.add(test::physicalState(), 1);
    ASSERT_NE(crate, nullptr);
    const wos::ObjectID id = crate->id();
    fixture.damage.setDeathHandler([&](const wos::DeathEvent&) { fixture.deaths.push_back({}); });

    fixture.damage.queue(hit(id, 30.0));
    std::vector<wos::DamageResult> results = fixture.process();
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].outcome, wos::DamageOutcome::Applied);
    EXPECT_EQ(static_cast<wos::PhysicalAsset*>(crate)->durability.currentDurability, 20.0);

    fixture.damage.queue(hit(id, 25.0));
    results = fixture.process();
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].outcome, wos::DamageOutcome::Destroyed);
    EXPECT_EQ(results[0].applied, 20.0);
    EXPECT_TRUE(static_cast<wos::PhysicalAsset*>(crate)->durability.exhausted());
    ASSERT_EQ(fixture.removals.size(), 1u);
    EXPECT_EQ(fixture.removals[0], id);
    EXPECT_TRUE(fixture.deaths.empty()) << "смерть — только у Character";

    fixture.damage.queue(hit(id, 25.0));
    results = fixture.process();
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].outcome, wos::DamageOutcome::Ignored);
    EXPECT_EQ(fixture.removals.size(), 1u);
}

TEST(DamageSystem, IgnoresNonDamageableUnknownAndInvalidEvents)
{
    Fixture fixture;
    wos::WorldObject* ground = fixture.add(test::staticState(), 1);
    wos::WorldObject* building = fixture.add(test::structuralState(), 2);
    ASSERT_NE(ground, nullptr);
    ASSERT_NE(building, nullptr);

    // StaticAsset и StructuralAsset по умолчанию не повреждаются (Classes § 7).
    fixture.damage.queue(hit(ground->id(), 10.0));
    fixture.damage.queue(hit(building->id(), 10.0));
    std::vector<wos::DamageResult> results = fixture.process();
    ASSERT_EQ(results.size(), 2u);
    for (const wos::DamageResult& result : results)
    {
        EXPECT_EQ(result.outcome, wos::DamageOutcome::Ignored) << result.target.value;
        EXPECT_EQ(result.applied, 0.0);
        EXPECT_FALSE(result.reason.empty());
    }

    // Неизвестная цель, недействительный id, нулевой, отрицательный и нечисловой урон.
    fixture.damage.queue(hit(wos::ObjectID::of(42), 10.0));
    fixture.damage.queue(hit(wos::ObjectID::invalid(), 10.0));
    wos::WorldObject* character = fixture.add(test::characterState(), 3);
    ASSERT_NE(character, nullptr);
    fixture.damage.queue(hit(character->id(), 0.0));
    fixture.damage.queue(hit(character->id(), -5.0));
    fixture.damage.queue(hit(character->id(), kNaN));
    results = fixture.process();
    ASSERT_EQ(results.size(), 5u);
    for (const wos::DamageResult& result : results)
        EXPECT_EQ(result.outcome, wos::DamageOutcome::Ignored) << result.target.value;
    EXPECT_EQ(static_cast<wos::Character*>(character)->health.currentHealth, 100.0);
    EXPECT_TRUE(fixture.removals.empty());
    EXPECT_EQ(fixture.registry.count(), 3u);
}

TEST(DamageSystem, ResultsFollowEventOrderAndQueueIsEmptyAfterProcess)
{
    Fixture fixture;
    wos::WorldObject* character = fixture.add(test::characterState(), 1);
    wos::WorldObject* crate = fixture.add(test::physicalState(), 2);
    ASSERT_NE(character, nullptr);
    ASSERT_NE(crate, nullptr);

    fixture.damage.queue(hit(crate->id(), 1.0));
    fixture.damage.queue(hit(wos::ObjectID::of(77), 0.0));   // неизвестная цель
    fixture.damage.queue(hit(character->id(), 1.0));
    EXPECT_EQ(fixture.damage.pendingCount(), 3u);

    const std::vector<wos::DamageResult> results = fixture.process();
    ASSERT_EQ(results.size(), 3u);
    EXPECT_EQ(results[0].target, crate->id());
    EXPECT_EQ(results[1].outcome, wos::DamageOutcome::Ignored);
    EXPECT_EQ(results[2].target, character->id());
    EXPECT_EQ(fixture.damage.pendingCount(), 0u);
    EXPECT_TRUE(fixture.process().empty());

    // clear() отбрасывает отложенные события (Stop).
    fixture.damage.queue(hit(character->id(), 1.0));
    fixture.damage.clear();
    EXPECT_EQ(fixture.damage.pendingCount(), 0u);
}
