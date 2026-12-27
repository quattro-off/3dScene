#include "testGuiUtils.h"

#include <gtest/gtest.h>

#include <string>

// Хост сцены (спецификация GUI v1.0 § 11.3.2): пустая сцена на старте,
// загрузка скелета подсистемой анимации, поколения, время жизни адаптера
// и источника анимации, уничтожение экземпляров старого скелета.

namespace
{
    using scene::Scene;
}

TEST(SceneHost, SceneStartsEmpty)
{
    // Скелет не загружается автоматически: на старте сцена пуста, плагин
    // инициализируется без скелета (загрузка — только вкладка Animation).
    Scene host;
    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_EQ(host.skeletonGeneration(), 0u);
    EXPECT_TRUE(host.skeletonPath().empty());
    EXPECT_EQ(host.skeleton(0), nullptr);
    EXPECT_EQ(host.skeletonAdapter(0), nullptr);
    EXPECT_EQ(host.animationSource(), nullptr);

    ASSERT_TRUE(host.initialize());
    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_EQ(host.plugin()->manager().instanceCount(), 0u);

    host.update(1.0 / 60.0);
    EXPECT_EQ(host.skeletonCount(), 0u);
}

TEST(SceneHost, LoadSkeletonCreatesScene)
{
    Scene host;
    std::string error;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;
    EXPECT_TRUE(error.empty());

    EXPECT_EQ(host.skeletonCount(), 1u);
    EXPECT_EQ(host.skeletonGeneration(), 1u);          // каждая успешная загрузка
    EXPECT_NE(host.skeleton(0), nullptr);
    EXPECT_NE(host.skeletonAdapter(0), nullptr);
    EXPECT_NE(host.animationSource(), nullptr);         // источник создан вместе со скелетом
    EXPECT_EQ(host.skeletonPath(), test::skeletonPathText());
    EXPECT_EQ(host.skeleton(1), nullptr);
    EXPECT_EQ(host.skeletonAdapter(1), nullptr);

    // Адаптер и источник относятся к скелету хоста.
    EXPECT_EQ(&host.skeletonAdapter(0)->skeleton(), host.skeleton(0));
    EXPECT_EQ(host.animationSource()->bindOrientations().size(), host.skeleton(0)->bones.size());
}

TEST(SceneHost, LoadSkeletonFailureLeavesSceneEmpty)
{
    Scene host;
    std::string error;
    EXPECT_FALSE(host.loadSkeleton("no/such/skeleton.xml", &error));
    EXPECT_FALSE(error.empty());

    EXPECT_EQ(host.skeletonCount(), 0u);
    EXPECT_EQ(host.skeletonGeneration(), 0u);
    EXPECT_TRUE(host.skeletonPath().empty());
    EXPECT_EQ(host.animationSource(), nullptr);
}

TEST(SceneHost, LoadSkeletonReplacesSceneAndBumpsGeneration)
{
    Scene host;
    std::string error;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;

    skel::Skeleton* skeletonBefore = host.skeleton(0);
    ragdoll::SkeletonAdapter* adapterBefore = host.skeletonAdapter(0);
    anim::AnimationSource* sourceBefore = host.animationSource();

    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;

    EXPECT_EQ(host.skeletonGeneration(), 2u);
    EXPECT_EQ(host.skeletonCount(), 1u);
    EXPECT_NE(host.skeleton(0), skeletonBefore);          // новый объект
    EXPECT_NE(host.skeletonAdapter(0), adapterBefore);    // адаптер пересоздан
    EXPECT_NE(host.animationSource(), sourceBefore);      // источник пересоздан (bind-позы заново)

    // Новая тройка согласована между собой.
    EXPECT_EQ(&host.skeletonAdapter(0)->skeleton(), host.skeleton(0));
    EXPECT_EQ(host.animationSource()->bindOrientations().size(), host.skeleton(0)->bones.size());
}

TEST(SceneHost, LoadSkeletonFailureKeepsScene)
{
    Scene host;
    std::string error;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;

    skel::Skeleton* skeletonBefore = host.skeleton(0);
    ragdoll::SkeletonAdapter* adapterBefore = host.skeletonAdapter(0);
    anim::AnimationSource* sourceBefore = host.animationSource();

    const std::string reason = "not cleared";
    error = reason;
    EXPECT_FALSE(host.loadSkeleton("no/such/skeleton.xml", &error));
    EXPECT_FALSE(error.empty());
    EXPECT_NE(error, reason);

    // Сцена остаётся прежней (§ 11.3.2, шаг 1: загрузка в отдельный объект).
    EXPECT_EQ(host.skeletonGeneration(), 1u);
    EXPECT_EQ(host.skeletonCount(), 1u);
    EXPECT_EQ(host.skeleton(0), skeletonBefore);
    EXPECT_EQ(host.skeletonAdapter(0), adapterBefore);
    EXPECT_EQ(host.animationSource(), sourceBefore);
    EXPECT_EQ(host.skeletonPath(), test::skeletonPathText());
}

TEST(SceneHost, SuccessfulLoadClearsError)
{
    Scene host;
    std::string error;
    EXPECT_FALSE(host.loadSkeleton("no/such/skeleton.xml", &error));
    ASSERT_FALSE(error.empty());

    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error));
    EXPECT_TRUE(error.empty());
}

TEST(SceneHost, LoadSkeletonDestroysInstancesOfOldSkeleton)
{
    Scene host;
    std::string error;
    std::string report;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;
    ASSERT_TRUE(host.initialize());

    ragdoll::RagdollProfile profile;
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
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;
    EXPECT_EQ(manager.activeCount(), 0u);
    EXPECT_EQ(manager.inactiveCount(), 0u);
    EXPECT_EQ(manager.instanceCount(), 0u);
}

TEST(SceneHost, SkeletonMayBeLoadedBeforeInitialize)
{
    // Порядок «загрузка, затем инициализация» легален: адаптер создаётся
    // с файлом, плагин подключается к уже готовому скелету.
    Scene host;
    std::string error;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;
    ASSERT_TRUE(host.initialize());

    ASSERT_NE(host.skeletonAdapter(0), nullptr);
    ragdoll::RagdollProfile profile;
    std::string report;
    ASSERT_TRUE(ragdoll::loadRagdollProfile(test::profilePathText(),
                                            *host.skeletonAdapter(0), profile, error, &report))
        << error;
    ragdoll::RagdollManager& manager = host.plugin()->manager();
    const ragdoll::RagdollHandle handle = manager.create(profile, *host.skeletonAdapter(0));
    ASSERT_TRUE(handle.isValid()) << manager.lastError();
    EXPECT_TRUE(manager.activate(handle, nullptr)) << manager.lastError();
}

TEST(SceneHost, ShutdownKeepsSkeletonAndAllowsReinitialize)
{
    // shutdown() останавливает плагин до уничтожения скелетов: скелет и
    // источник остаются; после shutdown() возможен новый initialize().
    Scene host;
    std::string error;
    ASSERT_TRUE(host.loadSkeleton(test::skeletonPathText(), &error)) << error;
    ASSERT_TRUE(host.initialize());

    skel::Skeleton* skeleton = host.skeleton(0);
    anim::AnimationSource* source = host.animationSource();
    host.shutdown();
    EXPECT_EQ(host.plugin(), nullptr);
    EXPECT_EQ(host.skeleton(0), skeleton);
    EXPECT_EQ(host.animationSource(), source);
    EXPECT_EQ(host.skeletonGeneration(), 1u);

    host.update(1.0 / 60.0);                // без плагина — пустая операция

    ASSERT_TRUE(host.initialize());
    EXPECT_EQ(host.plugin()->manager().instanceCount(), 0u);
    EXPECT_EQ(host.skeleton(0), skeleton);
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
