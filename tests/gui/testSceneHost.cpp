#include "testGuiUtils.h"

#include <gtest/gtest.h>

#include <string>

// Хост сцены (спецификация GUI v1.0 § 11.3.2): замена скелета и поколения,
// время жизни адаптера и источника анимации, уничтожение экземпляров
// старого скелета.

namespace
{
    using scene::Scene;
}

TEST(SceneHost, AddSkeletonLoadsScene)
{
    Scene host;
    ASSERT_TRUE(host.addSkeleton(test::skeletonPath().c_str()));

    EXPECT_EQ(host.skeletonCount(), 1u);
    EXPECT_EQ(host.skeletonGeneration(), 0u);           // на старте после первой загрузки — 0
    EXPECT_NE(host.skeleton(0), nullptr);
    EXPECT_NE(host.skeletonAdapter(0), nullptr);
    EXPECT_NE(host.animationSource(), nullptr);         // источник создан вместе со скелетом
    EXPECT_EQ(host.skeletonPath(), std::string(test::skeletonPath().c_str()));
    EXPECT_EQ(host.skeleton(1), nullptr);
    EXPECT_EQ(host.skeletonAdapter(1), nullptr);
}

TEST(SceneHost, AddSkeletonFailureLeavesSceneEmpty)
{
    Scene host;
    EXPECT_FALSE(host.addSkeleton("no/such/skeleton.xml"));
    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_EQ(host.animationSource(), nullptr);
}

TEST(SceneHost, LoadSkeletonReplacesSceneAndBumpsGeneration)
{
    Scene host;
    ASSERT_TRUE(host.addSkeleton(test::skeletonPath().c_str()));

    skel::Skeleton* skeletonBefore = host.skeleton(0);
    ragdoll::SkeletonAdapter* adapterBefore = host.skeletonAdapter(0);
    anim::AnimationSource* sourceBefore = host.animationSource();

    std::string error;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPath().c_str(), &error)) << error;

    EXPECT_EQ(host.skeletonGeneration(), 1u);
    EXPECT_NE(host.skeleton(0), skeletonBefore);          // новый объект
    EXPECT_NE(host.skeletonAdapter(0), adapterBefore);    // адаптер пересоздан
    EXPECT_NE(host.animationSource(), sourceBefore);      // источник пересоздан (bind-позы заново)

    ASSERT_TRUE(host.loadSkeleton(test::skeletonPath().c_str(), &error)) << error;
    EXPECT_EQ(host.skeletonGeneration(), 2u);
}

TEST(SceneHost, LoadSkeletonFailureKeepsScene)
{
    Scene host;
    ASSERT_TRUE(host.addSkeleton(test::skeletonPath().c_str()));

    skel::Skeleton* skeletonBefore = host.skeleton(0);
    anim::AnimationSource* sourceBefore = host.animationSource();

    std::string error;
    EXPECT_FALSE(host.loadSkeleton("no/such/skeleton.xml", &error));
    EXPECT_FALSE(error.empty());

    // Сцена остаётся прежней (§ 11.3.2, шаг 1: загрузка в отдельный объект).
    EXPECT_EQ(host.skeletonGeneration(), 0u);
    EXPECT_EQ(host.skeletonCount(), 1u);
    EXPECT_EQ(host.skeleton(0), skeletonBefore);
    EXPECT_EQ(host.animationSource(), sourceBefore);
}

TEST(SceneHost, LoadSkeletonDestroysInstancesOfOldSkeleton)
{
    Scene host;
    ASSERT_TRUE(host.addSkeleton(test::skeletonPath().c_str()));
    ASSERT_TRUE(host.initialize());

    ragdoll::RagdollProfile profile;
    std::string error;
    std::string report;
    ASSERT_TRUE(ragdoll::loadRagdollProfile(test::profilePathText(),
                                            *host.skeletonAdapter(0), profile, error, &report))
        << error;
    ASSERT_TRUE(host.skeletonAdapter(0)->setProfile(profile, error)) << error;

    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    ASSERT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();
    EXPECT_EQ(manager.activeCount(), 1u);

    // Замена: loadSkeleton уничтожает экземпляры старого адаптера
    // (§ 11.3.2, шаг 2; спецификация Ragdoll v1.2 § 5.4).
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPath().c_str(), &error)) << error;
    EXPECT_EQ(manager.activeCount(), 0u);
    EXPECT_EQ(manager.inactiveCount(), 0u);
}

TEST(SceneHost, InitializeIsIdempotent)
{
    Scene host;
    ASSERT_TRUE(host.initialize());
    ragdoll::IRagdollPlugin* plugin = host.plugin();
    ASSERT_NE(plugin, nullptr);

    EXPECT_TRUE(host.initialize());              // повторный вызов — no-op
    EXPECT_EQ(host.plugin(), plugin);
}