#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "animation/animationPlayer.h"
#include "chainPosition.h"

// Плеер анимации (спецификация Animation v1.0 § 4.3, § 6.3–6.4): клип, время,
// скорость, зацикливание и вычисление поз прямой кинематикой.

namespace
{
    using anim::AnimationClip;
    using anim::AnimationPlayer;
    using anim::BonePose;
    using osg::Quatd;
    using osg::Vec3d;

    constexpr double kEps = 1e-9;

    // Две позы совпадают в пределах допуска.
    void expectSamePose(const BonePose& a, const BonePose& b)
    {
        EXPECT_LT((a.position - b.position).length(), kEps);
        EXPECT_LT(test::rotationBetween(a.worldOrientation, b.worldOrientation), kEps);
        EXPECT_LT(test::rotationBetween(a.localOrientation, b.localOrientation), kEps);
    }
}

TEST_F(AnimationFixture, EvaluateWithoutClipReturnsBindPose)
{
    // § 6.3: без клипа плеер возвращает bind-позу. Независимая проверка —
    // прямая кинематика проекта (skel::ChainFk) по цепочкам Skeleton::chains:
    // позиции и мировые ориентации должны совпасть со всей точностью.
    AnimationPlayer player(skeleton);
    std::vector<BonePose> poses;
    player.evaluate(0.0, poses);

    ASSERT_EQ(poses.size(), skeleton.bones.size());

    skel::ChainFk fk(skeleton.bones, skeleton.world_root_position);
    for (size_t index = 0; index < skeleton.bones.size(); ++index)
    {
        const std::string name(skeleton.bones[index]->get_id().c_str());
        ASSERT_LT(index, skeleton.chains.size()) << name;

        const ed::vector<uint32_t>& chain = skeleton.chains[index];
        fk.reset(chain.size(), skeleton.world_root_position);
        const Vec3d expectedPosition = fk.world_position(chain, 0);
        const Quatd expectedOrientation = fk.world_orientation(chain, 0);

        EXPECT_LT((poses[index].position - expectedPosition).length(), kEps) << name;
        EXPECT_LT(test::rotationBetween(poses[index].worldOrientation,
                                        expectedOrientation), kEps) << name;
        // Кость без трека использует bind-ориентацию.
        EXPECT_LT(test::rotationBetween(poses[index].localOrientation,
                                        skeleton.bones[index]->get_orientation()), kEps) << name;
    }
}

TEST_F(AnimationFixture, SlerpMidpointIsHalfTurn)
{
    // § 6.3: середина интервала между двумя кадрами даёт поворот ровно
    // посередине (slerp).
    const AnimationClip clip = test::makeSpineClip(1.0);   // identity → 90° вокруг Z
    AnimationPlayer player(skeleton);
    player.setClip(&clip);

    const size_t spine = boneIndexOf("typeV_Spine");
    std::vector<BonePose> poses;

    player.evaluate(0.0, poses);
    EXPECT_LT(test::rotationBetween(poses[spine].localOrientation, Quatd()), kEps);

    player.evaluate(0.5, poses);
    const Quatd expected = test::rot('z', 0.25 * std::numbers::pi);   // 45°
    EXPECT_LT(test::rotationBetween(poses[spine].localOrientation, expected), kEps);

    player.evaluate(1.0, poses);
    EXPECT_LT(test::rotationBetween(poses[spine].localOrientation,
                                    test::rot('z', 0.5 * std::numbers::pi)), kEps);
}

TEST_F(AnimationFixture, OutOfRangeTimeClampsToEdgeKeys)
{
    // Вне диапазона кадров значение крайнего кадра (§ 3.1).
    const AnimationClip clip = test::makeSpineClip(1.0);
    AnimationPlayer player(skeleton);
    player.setClip(&clip);

    std::vector<BonePose> atZero, atDuration, before, after;
    player.evaluate(0.0, atZero);
    player.evaluate(1.0, atDuration);
    player.evaluate(-5.0, before);
    player.evaluate(100.0, after);

    ASSERT_EQ(before.size(), atZero.size());
    ASSERT_EQ(after.size(), atDuration.size());
    for (size_t index = 0; index < atZero.size(); ++index)
    {
        expectSamePose(before[index], atZero[index]);
        expectSamePose(after[index], atDuration[index]);
    }
}

TEST_F(AnimationFixture, BoneWithoutTrackKeepsBindOrientation)
{
    // Клип только для typeV_Spine; у typeV_Head трека нет — локальная
    // ориентация bind, а мировая собирается как в ChainFk: локальная
    // затем мировая родителя (запись osgMath: a * b — «сначала a, затем b»).
    const AnimationClip clip = test::makeSpineClip(1.0);
    AnimationPlayer player(skeleton);
    player.setClip(&clip);

    const size_t head = boneIndexOf("typeV_Head");
    ASSERT_GT(skeleton.chains[head].size(), 1u);
    const size_t headParent = skeleton.chains[head][1];   // родитель — второй элемент цепочки

    std::vector<BonePose> poses;
    player.evaluate(0.5, poses);

    EXPECT_LT(test::rotationBetween(poses[head].localOrientation,
                                    skeleton.bones[head]->get_orientation()), kEps);

    const Quatd expectedWorld =
        poses[head].localOrientation * poses[headParent].worldOrientation;
    EXPECT_LT(test::rotationBetween(poses[head].worldOrientation, expectedWorld), kEps);
}

TEST_F(AnimationFixture, RootTrackMovesBaseCapturedAtConstruction)
{
    // Позиция корня — база, захваченная при построении плеера, плюс смещение
    // трека корня; последующее изменение skeleton.world_root_position на базу
    // не влияет (§ 4.3: живое чтение дало бы накопление смещения).
    const AnimationClip clip = test::makeRootClip(2.0);   // 0 → 0.3 м за 2 с
    const Vec3d base = skeleton.world_root_position;

    AnimationPlayer player(skeleton);
    player.setClip(&clip);

    const size_t root = player.rootBoneIndex();
    std::vector<BonePose> poses;

    player.evaluate(0.0, poses);
    EXPECT_LT((poses[root].position - base).length(), kEps);

    player.evaluate(1.0, poses);
    EXPECT_LT((poses[root].position - (base + Vec3d(0.15, 0.0, 0.0))).length(), kEps);

    skeleton.world_root_position = base + Vec3d(10.0, 0.0, 0.0);
    player.evaluate(1.0, poses);
    EXPECT_LT((poses[root].position - (base + Vec3d(0.15, 0.0, 0.0))).length(), kEps);
}

TEST_F(AnimationFixture, TimeControlsFollowSpec)
{
    // § 6.4: tick, seek, stop, setClip, loop — поведение времени.
    AnimationClip clip = test::makeRootClip(1.0);
    AnimationPlayer player(skeleton);

    // Без клипа время всегда 0, tick ничего не делает.
    EXPECT_DOUBLE_EQ(player.duration(), 0.0);
    player.play();
    player.tick(1.0);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);

    player.setClip(&clip);
    EXPECT_EQ(player.clip(), &clip);
    EXPECT_DOUBLE_EQ(player.duration(), 1.0);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    EXPECT_FALSE(player.playing());        // setClip сбрасывает проигрывание

    // Пауза: tick ничего не делает.
    player.tick(0.5);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);

    // Проигрывание без loop: зажим на duration, playing сохраняется.
    player.play();
    player.tick(0.6);
    player.tick(0.6);
    EXPECT_DOUBLE_EQ(player.time(), 1.0);
    EXPECT_TRUE(player.playing());

    // С loop: время идёт по кругу (fmod).
    player.setLoop(true);
    player.setClip(&clip);                 // сброс: время 0, playing false
    player.play();
    player.tick(1.5);
    EXPECT_DOUBLE_EQ(player.time(), 0.5);
    player.tick(0.5);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);  // fmod(1.0, 1.0) == 0

    // stop: пауза и обнуление времени.
    player.tick(0.25);
    player.stop();
    EXPECT_FALSE(player.playing());
    EXPECT_DOUBLE_EQ(player.time(), 0.0);

    // seek зажимает в [0, duration].
    player.seek(-1.0);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    player.seek(5.0);
    EXPECT_DOUBLE_EQ(player.time(), 1.0);
    player.seek(0.4);
    EXPECT_DOUBLE_EQ(player.time(), 0.4);

    // Снятие клипа сбрасывает состояние.
    player.setClip(nullptr);
    EXPECT_EQ(player.clip(), nullptr);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    EXPECT_FALSE(player.playing());
}

TEST_F(AnimationFixture, SpeedScalesTimeAndIgnoresNonPositive)
{
    AnimationClip clip = test::makeRootClip(10.0);
    AnimationPlayer player(skeleton);
    player.setClip(&clip);
    player.play();

    player.setSpeed(2.0);
    player.tick(0.5);
    EXPECT_DOUBLE_EQ(player.time(), 1.0);

    // Неположительная скорость игнорируется (§ 4.3: только > 0).
    player.setSpeed(0.0);
    player.tick(0.5);
    EXPECT_DOUBLE_EQ(player.time(), 2.0);
    player.setSpeed(-1.0);
    player.tick(0.5);
    EXPECT_DOUBLE_EQ(player.time(), 3.0);
}

TEST_F(AnimationFixture, SetClipRebuildsTrackMapping)
{
    AnimationClip first = test::makeRootClip(1.0);
    AnimationClip second = test::makeRootClip(2.0);
    AnimationPlayer player(skeleton);

    player.setClip(&first);
    player.play();
    player.tick(0.5);

    player.setClip(&second);
    EXPECT_EQ(player.clip(), &second);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    EXPECT_FALSE(player.playing());

    // Индекс трека перестроен: на t = 1.0 корень второго клипа — 0.15 м.
    const Vec3d base = skeleton.world_root_position;
    std::vector<BonePose> poses;
    player.evaluate(1.0, poses);
    EXPECT_LT((poses[player.rootBoneIndex()].position -
               (base + Vec3d(0.15, 0.0, 0.0))).length(), kEps);
}

TEST_F(AnimationFixture, EvaluateFillsAllBonesAndRootIndex)
{
    AnimationPlayer player(skeleton);
    std::vector<BonePose> poses(3);        // мусор — evaluate очищает и дополняет
    player.evaluate(0.0, poses);
    EXPECT_EQ(poses.size(), skeleton.bones.size());
    EXPECT_EQ(skeleton.bones.size(), 75u);

    // Индекс корневой кости указывает на Skeleton::skeleton.
    EXPECT_EQ(skeleton.bones[player.rootBoneIndex()], &skeleton.skeleton);
}

TEST_F(AnimationFixture, ZeroDurationClipDoesNotAdvance)
{
    // Единственный кадр на нуле: длительность 0, tick не двигает время.
    AnimationClip clip;
    clip.duration = 0.0;
    anim::Keyframe key;
    clip.root = {key};

    AnimationPlayer player(skeleton);
    player.setClip(&clip);
    player.play();
    player.tick(1.0);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
}