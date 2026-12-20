#include "testUtils.h"

#include <gtest/gtest.h>

#include "skeleton.h"
#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/iRagdollScene.h"
#include "ragdoll/ragdollManager.h"
#include "ragdoll/ragdollProfile.h"
#include "ragdoll/ragdollTypes.h"
#include "ragdoll/skeletonAdapter.h"

#include <osg/Quatd>
#include <osg/Vec3d>

#include <memory>

// Интеграционные тесты каркаса плагина (этапы 0–1 спецификации): жизненный цикл плагина, пустой
// менеджер и адаптер скелета. Проверяется только каркасное поведение — физика
// в этих тестах не запускается.

namespace
{
    // Сцена без скелетов: плагин подключается к пустой сцене.
    class EmptyScene final : public ragdoll::IRagdollScene
    {
    public:
        size_t skeletonCount() const override { return 0; }
        ragdoll::SkeletonAdapter* skeletonAdapter(size_t) override { return nullptr; }
    };

    // Плагин освобождается только через destroyRagdollPlugin().
    struct PluginDeleter
    {
        void operator()(ragdoll::IRagdollPlugin* plugin) const
        {
            ragdoll::destroyRagdollPlugin(plugin);
        }
    };

    using PluginPtr = std::unique_ptr<ragdoll::IRagdollPlugin, PluginDeleter>;

    PluginPtr createPlugin()
    {
        return PluginPtr(ragdoll::createRagdollPlugin());
    }
}

TEST(RagdollPlugin, IsCreatedWithEmptyManager)
{
    PluginPtr plugin = createPlugin();
    ASSERT_NE(plugin, nullptr);

    const ragdoll::RagdollManager& manager = plugin->manager();
    EXPECT_EQ(manager.inactiveCount(), 0u);
    EXPECT_EQ(manager.activeCount(), 0u);
    EXPECT_EQ(manager.stableCount(), 0u);
    EXPECT_EQ(manager.statistics().stepCount, 0u);
}

TEST(RagdollPlugin, UpdateBeforeInitializeDoesNothing)
{
    PluginPtr plugin = createPlugin();
    ASSERT_NE(plugin, nullptr);

    plugin->update(1.0 / 60.0);
    EXPECT_EQ(plugin->manager().statistics().stepCount, 0u);
}

TEST(RagdollPlugin, InitializesOnceUntilShutdown)
{
    EmptyScene scene;
    PluginPtr plugin = createPlugin();
    ASSERT_NE(plugin, nullptr);

    EXPECT_TRUE(plugin->initialize(scene));
    // Повторная инициализация без shutdown() запрещена.
    EXPECT_FALSE(plugin->initialize(scene));

    plugin->update(1.0 / 60.0);
    plugin->shutdown();

    // После shutdown() плагин можно инициализировать снова.
    EXPECT_TRUE(plugin->initialize(scene));
}

TEST(RagdollManager, EmptyManagerRejectsHandles)
{
    PluginPtr plugin = createPlugin();
    ASSERT_NE(plugin, nullptr);
    ragdoll::RagdollManager& manager = plugin->manager();

    const ragdoll::RagdollHandle handle = ragdoll::RagdollHandle::invalid();
    ASSERT_FALSE(handle.isValid());
    EXPECT_EQ(manager.get(handle), nullptr);
    EXPECT_FALSE(manager.activate(handle));

    const osg::Vec3d zero(0.0, 0.0, 0.0);
    EXPECT_FALSE(manager.applyForce(handle, 0, zero));
    EXPECT_FALSE(manager.applyForceAt(handle, 0, zero, zero));
    EXPECT_FALSE(manager.applyTorque(handle, 0, zero));
    EXPECT_FALSE(manager.applyImpulse(handle, 0, zero));
    EXPECT_FALSE(manager.applyImpulseAt(handle, 0, zero, zero));
    EXPECT_FALSE(manager.applyAngularImpulse(handle, 0, zero));

    EXPECT_FALSE(manager.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), zero).isValid());
    EXPECT_FALSE(manager.addStaticBox(zero, osg::Quatd(), osg::Vec3d(1.0, 1.0, 1.0)).isValid());
    EXPECT_FALSE(manager.addStaticSphere(zero, 0.5).isValid());
    EXPECT_FALSE(manager.addStaticCapsule(zero, osg::Quatd(), 0.5, 0.1).isValid());

    // Недействительные handle и пустые операции безопасны.
    manager.removeStaticBody(ragdoll::StaticBodyHandle::invalid());
    manager.destroy(handle);
    manager.clear();
    ragdoll::RagdollDebugData debugData;
    manager.collectDebugData(debugData);
    EXPECT_TRUE(debugData.bodies.empty());
}

TEST(RagdollManager, CreateReportsNotImplemented)
{
    PluginPtr plugin = createPlugin();
    ASSERT_NE(plugin, nullptr);

    skel::Skeleton skeleton;
    ASSERT_TRUE(skeleton.load(test::skeletonPath()));
    std::unique_ptr<ragdoll::SkeletonAdapter> adapter = ragdoll::createSkeletonAdapter(skeleton);
    ASSERT_NE(adapter, nullptr);

    ragdoll::RagdollProfile profile;
    ragdoll::RagdollManager& manager = plugin->manager();
    EXPECT_FALSE(manager.create(profile, *adapter).isValid());
    EXPECT_FALSE(manager.lastError().empty());
}

TEST(RagdollProfile, BodyIndexFindsBodyById)
{
    ragdoll::RagdollProfile profile;
    ragdoll::BodySettings body;
    body.id = "Head";
    profile.bodies.push_back(body);

    EXPECT_EQ(profile.bodyIndex("Head"), 0u);
    EXPECT_EQ(profile.bodyIndex("Foot"), ragdoll::RagdollProfile::npos);
}

TEST(SkeletonAdapter, IsCreatedForLoadedSkeleton)
{
    skel::Skeleton skeleton;
    ASSERT_TRUE(skeleton.load(test::skeletonPath()));

    std::unique_ptr<ragdoll::SkeletonAdapter> adapter = ragdoll::createSkeletonAdapter(skeleton);
    ASSERT_NE(adapter, nullptr);
    EXPECT_EQ(&adapter->skeleton(), &skeleton);

    // Каркас: адаптер не читает и не пишет позу, но все операции безопасны.
    EXPECT_TRUE(adapter->readPose().empty());
    ragdoll::SkeletonMotion motion;
    EXPECT_FALSE(adapter->readMotion(motion));
    adapter->samplePose(0.0);
    adapter->writePose(ragdoll::SkeletonPose{});
    adapter->invalidatePoseCache();
}
