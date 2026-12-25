#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "animation/animationSource.h"

// Источник позы (спецификация Animation v1.0 § 4.4, § 6.5): запись поз
// в Skeleton, монотонное время отсчётов samplePose(), bind-поза, отсутствие
// накопления смещения корня.

namespace
{
    using anim::AnimationClip;
    using anim::AnimationSource;
    using osg::Quatd;
    using osg::Vec3d;

    constexpr double kEps = 1e-9;
}

TEST_F(AnimationFixture, UpdateWhilePlayingWritesPosesAndSamples)
{
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    const AnimationClip clip = test::makeSpineClip(1.0);
    source.player().setClip(&clip);
    source.player().play();

    EXPECT_TRUE(source.update(0.5));
    EXPECT_DOUBLE_EQ(source.player().time(), 0.5);

    // Тип V Spine на t = 0.5 — середина между кадрами: 45° вокруг Z.
    const size_t spine = boneIndexOf("typeV_Spine");
    const Quatd expected = test::rot('z', 0.25 * std::numbers::pi);
    EXPECT_LT(test::rotationBetween(skeleton.bones[spine]->get_orientation(),
                                    expected), kEps);

    // samplePose вызван один раз с временем часов источника.
    ASSERT_EQ(adapter.sampleTimes.size(), 1u);
    EXPECT_DOUBLE_EQ(adapter.sampleTimes[0], 0.5);
}

TEST_F(AnimationFixture, UpdatePausedOrWithoutClipDoesNothing)
{
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    // Плеер не играет: скелет не трогается, отсчётов нет (§ 6.5).
    EXPECT_FALSE(source.update(0.1));
    EXPECT_TRUE(adapter.sampleTimes.empty());

    // Играет, но клип не установлен.
    source.player().play();
    EXPECT_FALSE(source.update(0.1));
    EXPECT_TRUE(adapter.sampleTimes.empty());
}

TEST_F(AnimationFixture, SampleTimesStrictlyIncrease)
{
    // § 6.5: время отсчётов монотонно неубывает (update добавляет deltaTime,
    // applyAt — фиксированный 1/60 с).
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    const AnimationClip clip = test::makeRootClip(10.0);
    source.player().setClip(&clip);
    source.player().play();

    source.update(0.1);        // часы 0.1
    source.applyAt(5.0);       // часы 0.1 + 1/60
    source.update(0.2);        // часы 0.1 + 1/60 + 0.2
    source.applyAt(0.0);       // часы + 1/60

    ASSERT_EQ(adapter.sampleTimes.size(), 4u);
    for (size_t index = 1; index < adapter.sampleTimes.size(); ++index)
        EXPECT_GT(adapter.sampleTimes[index], adapter.sampleTimes[index - 1]);
}

TEST_F(AnimationFixture, ApplyAtSeeksAndWritesPose)
{
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    const AnimationClip clip = test::makeRootClip(1.0);
    source.player().setClip(&clip);

    source.applyAt(0.5);
    EXPECT_DOUBLE_EQ(source.player().time(), 0.5);

    // Корень: база источника плюс 0.15 м по X (0.3 м/с × 0.5 с).
    const Vec3d expectedRoot = source.bindRootPosition() + Vec3d(0.15, 0.0, 0.0);
    EXPECT_LT((skeleton.world_root_position - expectedRoot).length(), kEps);

    ASSERT_EQ(adapter.sampleTimes.size(), 1u);

    // applyAt зажимает время в диапазон клипа (seek).
    source.applyAt(-5.0);
    EXPECT_DOUBLE_EQ(source.player().time(), 0.0);
    source.applyAt(100.0);
    EXPECT_DOUBLE_EQ(source.player().time(), 1.0);
}

TEST_F(AnimationFixture, ResetToBindRestoresPoseAndStopsPlayer)
{
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    const AnimationClip clip = test::makeRootClip(1.0);
    source.player().setClip(&clip);
    source.player().play();
    source.update(0.4);

    // «Испортим» скелет: произвольные ориентации и позиция корня.
    const Quatd garbage = test::rot('x', 1.0);
    for (auto bone : skeleton.bones)
        bone->set_orientation(garbage);
    skeleton.world_root_position = skeleton.world_root_position + Vec3d(0.0, 5.0, 0.0);

    const size_t sampleCount = adapter.sampleTimes.size();
    source.resetToBind();

    // Все кости — bind-ориентации, захваченные при создании источника.
    ASSERT_EQ(source.bindOrientations().size(), skeleton.bones.size());
    for (size_t index = 0; index < skeleton.bones.size(); ++index)
        test::expectSameQuat(skeleton.bones[index]->get_orientation(),
                             source.bindOrientations()[index]);
    EXPECT_LT((skeleton.world_root_position - source.bindRootPosition()).length(), kEps);

    // Плеер остановлен.
    EXPECT_FALSE(source.player().playing());
    EXPECT_DOUBLE_EQ(source.player().time(), 0.0);

    // И отсчёт адаптеру отправлен.
    EXPECT_EQ(adapter.sampleTimes.size(), sampleCount + 1);
}

TEST_F(AnimationFixture, BindPoseCapturedAtConstruction)
{
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    const size_t spine = boneIndexOf("typeV_Spine");
    const Quatd original = skeleton.bones[spine]->get_orientation();

    skeleton.bones[spine]->set_orientation(test::rot('z', 2.0));

    // Захваченное при создании значение не меняется вместе со скелетом.
    test::expectSameQuat(source.bindOrientations()[spine], original);
    source.resetToBind();
    test::expectSameQuat(skeleton.bones[spine]->get_orientation(), original);
}

TEST_F(AnimationFixture, RootPositionDoesNotAccumulateAcrossUpdates)
{
    // writePoses перезаписывает world_root_position позой плеера (база +
    // смещение трека), а не прибавляет смещение к текущей позиции корня.
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    const AnimationClip clip = test::makeRootClip(1.0);   // 0.3 м за 1 с
    source.player().setClip(&clip);
    source.player().play();

    const Vec3d base = source.bindRootPosition();

    source.update(0.5);
    EXPECT_LT((skeleton.world_root_position - (base + Vec3d(0.15, 0.0, 0.0))).length(), kEps);

    source.update(0.5);   // t = 1.0
    EXPECT_LT((skeleton.world_root_position - (base + Vec3d(0.30, 0.0, 0.0))).length(), kEps);

    source.update(0.5);   // время зажато на 1.0 — позиция больше не растёт
    EXPECT_LT((skeleton.world_root_position - (base + Vec3d(0.30, 0.0, 0.0))).length(), kEps);
}