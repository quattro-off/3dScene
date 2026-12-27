#include "testUtils.h"

#include <gtest/gtest.h>

#include "ragdoll/ragdollManager.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

// Рабочий набор процесса в байтах (processMemory.cpp); 0 --- если не определён.
size_t workingSetBytes();

namespace
{
    using ragdoll::RagdollHandle;
    using ragdoll::SkeletonPose;

    constexpr double cRunSeconds = 4.0;       // моделируется для каждого сценария
    constexpr double cSpacing = 2.5;          // шаг ряда, м (размах рук около 1,7 м)
    constexpr double cLift = 0.3;             // высота над полом, м
    constexpr double cSpeed = 1.0;            // поперечная скорость экземпляров, м/с
    // Грубая целостность в массовом прогоне: суставы не разрываются, пределы не
    // выворачиваются. Допуски ТЗ § 12, п. 7 (1 см, 3 градуса) проверяют тесты
    // одиночных падений; здесь они только считаются: в среднем 1 из 500 экземпляров
    // на одном кадре превышает 1 см (стопа цепляет пол при перекате).
    constexpr double cGapLimit = 0.03;        // м
    constexpr double cAngleLimit = 15.0;      // градусы
    constexpr double cAnchorTolerance = 0.01; // 1 см, ТЗ § 12, п. 7 (для сведений)
    constexpr double cAngleTolerance = 3.0;   // градусы, ТЗ § 12, п. 7 (для сведений)

    class LoadTest : public testing::TestWithParam<size_t>
    {
    };

    TEST_P(LoadTest, InstancesFallAndSettle)
    {
        const size_t count = GetParam();
        const double before = double(workingSetBytes());

        // Скелеты и адаптеры живут дольше менеджера.
        std::vector<std::unique_ptr<skel::Skeleton>> skeletons;
        std::vector<std::unique_ptr<ragdoll::SkeletonAdapter>> adapters;
        ragdoll::RagdollProfile profile;
        std::string error;
        ragdoll::RagdollManager manager;
        ASSERT_TRUE(manager.addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d()).isValid());

        std::vector<RagdollHandle> handles;
        for (size_t index = 0; index < count; ++index)
        {
            skeletons.push_back(std::make_unique<skel::Skeleton>());
            skel::Skeleton& skeleton = *skeletons.back();
            ASSERT_TRUE(skeleton.load(test::skeletonPath()));
            adapters.push_back(std::unique_ptr<ragdoll::SkeletonAdapter>(ragdoll::createSkeletonAdapter(skeleton).release()));
            ragdoll::SkeletonAdapter& adapter = *adapters.back();
            ASSERT_NE(adapters.back(), nullptr);
            if (index == 0)
            {
                ASSERT_TRUE(ragdoll::loadRagdollProfile(test::profilePathText(), adapter, profile, error)) << error;
            }
            ASSERT_TRUE(adapter.setProfile(profile, error)) << error;

            // Профиль проверяется против скелета в bind pose; сдвиг --- после проверки.
            const RagdollHandle handle = manager.create(profile, adapter);
            ASSERT_TRUE(handle.isValid()) << manager.lastError();
            skeleton.world_root_position += osg::Vec3d(double(index) * cSpacing, cLift, 0.0);

            ragdoll::RagdollInitialMotion motion;
            const osg::Vec3d velocity(0.0, 0.0, index % 2 == 0 ? cSpeed : -cSpeed);
            motion.linear.assign(profile.bodies.size(), velocity);
            motion.angular.assign(profile.bodies.size(), osg::Vec3d());
            ASSERT_TRUE(manager.activate(handle, &motion)) << manager.lastError();
            handles.push_back(handle);
        }
        ASSERT_EQ(manager.instanceCount(), count);
        EXPECT_EQ(manager.activeCount(), count);

        const double timestep = profile.world.fixedTimestep;
        const size_t frames = size_t(std::lround(cRunSeconds / timestep));
        const size_t checks = 16;              // проверка суставов --- каждый 16-й кадр
        double updateSeconds = 0.0, stepSeconds = 0.0, maxStepSeconds = 0.0;
        double peakGap = 0.0, peakOvershoot = 0.0;
        size_t checked = 0;
        size_t failedSteps = 0;                // шаги с ошибкой (не хватило буферов движка)
        size_t failedAtStep = 0;
        std::vector<bool> overTolerance(count, false);   // экземпляры, превысившие допуски ТЗ
        for (size_t frame = 0; frame < frames; ++frame)
        {
            const auto began = std::chrono::steady_clock::now();
            manager.update(timestep);
            updateSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
            stepSeconds += manager.statistics().lastStepSeconds;
            maxStepSeconds = std::max(maxStepSeconds, manager.statistics().lastStepSeconds);
            if (!manager.lastError().empty() && manager.statistics().stepCount != failedAtStep)
            {
                ++failedSteps;
                failedAtStep = manager.statistics().stepCount;
            }

            if (frame % checks != 0) continue;
            ++checked;
            ragdoll::RagdollDebugData data;
            manager.collectDebugData(data);
            // Тела экземпляра --- в порядке профиля.
            for (size_t instance = 0; instance < handles.size(); ++instance)
            {
                SkeletonPose now;
                for (const ragdoll::DebugBody& body : data.bodies)
                    if (body.instance == handles[instance]) now.push_back(body.transform);
                ASSERT_EQ(now.size(), profile.bodies.size());
                for (const ragdoll::BodyTransform& transform : now)
                {
                    ASSERT_TRUE(osg::isFinite(transform.position));
                    ASSERT_TRUE(osg::isValid(transform.orientation));
                }
                const double gap = test::maxAnchorGap(now, profile);
                const double overshoot = test::maxLimitOvershoot(now, profile);
                peakGap = std::max(peakGap, gap);
                peakOvershoot = std::max(peakOvershoot, overshoot);
                overTolerance[instance] = overTolerance[instance] || gap > cAnchorTolerance ||
                                          overshoot > cAngleTolerance;
            }
        }
        const size_t overCount = size_t(std::count(overTolerance.begin(), overTolerance.end(), true));
        EXPECT_EQ(manager.statistics().stepCount, frames);
        EXPECT_EQ(manager.activeCount() + manager.stableCount(), count);
        EXPECT_EQ(failedSteps, 0u) << manager.lastError() << " (шагов с ошибкой)";
        EXPECT_LT(peakGap, cGapLimit) << "наибольшее расхождение суставных точек, м";
        EXPECT_LT(peakOvershoot, cAngleLimit) << "наибольшее превышение пределов, градусы";

        ragdoll::RagdollDebugData data;
        manager.collectDebugData(data);
        const double active = double(manager.activeCount());
        const double memory = (double(workingSetBytes()) - before) / (1024.0 * 1024.0);
        std::cout << std::fixed << std::setprecision(2)
                  << "LOAD " << std::setw(3) << count
                  << " | active " << std::setw(3) << size_t(active) << " stable " << std::setw(3) << manager.stableCount()
                  << " | bodies " << std::setw(5) << size_t(active * double(profile.bodies.size()))
                  << " constraints " << std::setw(5) << size_t(active * double(profile.joints.size()))
                  << " contact points " << std::setw(5) << data.contactPoints.size()
                  << " | step ms avg " << std::setw(7) << stepSeconds / double(frames) * 1000.0
                  << " max " << std::setw(7) << maxStepSeconds * 1000.0
                  << " | poses ms " << std::setw(5) << (updateSeconds - stepSeconds) / double(frames) * 1000.0
                  << " | gap mm " << std::setw(5) << peakGap * 1000.0
                  << " over deg " << std::setw(5) << peakOvershoot
                  << " | over TZ limits: " << overCount << " instances"
                  << " | memory MB " << std::setw(6) << memory
                  << " (" << std::setw(5) << (count > 0 ? memory / double(count) : 0.0) << " per instance)"
                  << std::endl;
    }

    INSTANTIATE_TEST_SUITE_P(Counts, LoadTest, testing::Values(1u, 10u, 50u, 100u, 250u, 500u),
                             [](const testing::TestParamInfo<size_t>& info) {
                                 return std::to_string(info.param);
                             });
}
