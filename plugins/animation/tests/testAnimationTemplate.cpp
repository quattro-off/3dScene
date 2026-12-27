#include "testUtils.h"

#include <gtest/gtest.h>

#include <numbers>
#include <string>
#include <vector>

#include "animation/animationLoader.h"
#include "animation/animationSource.h"

namespace
{
    using anim::AnimationClip;
    using anim::AnimationPlayer;
    using anim::AnimationSource;
    using anim::BonePose;
    using osg::Quatd;
    using osg::Vec3d;
}

// Тесты шаблона подсистемы анимации (спецификация Animation v1.0 § 2.4, § 6):
// наполнение плагина не определено. Работают захват bind-позы загруженного скелета,
// возврат в неё и транспорт плеера; заглушки честно сообщают «не реализовано».

TEST_F(AnimationFixture, ClipLoaderReportsThatItIsNotImplemented)
{
    // Клип не загружается, ошибка называет причину, объект клипа не меняется.
    AnimationClip clip;
    clip.name = "unchanged";
    clip.fps = 42;
    clip.duration = 7.0;

    std::string error;
    EXPECT_FALSE(anim::loadAnimationClip("clip.xml", skeleton, clip, error));
    EXPECT_NE(error.find("не реализовано"), std::string::npos) << error;
    EXPECT_EQ(clip.name, "unchanged");
    EXPECT_EQ(clip.fps, 42);
    EXPECT_DOUBLE_EQ(clip.duration, 7.0);
    EXPECT_TRUE(clip.tracks.empty());

    // Каталог клипов не сканируется, список не меняется.
    std::vector<std::string> files{"keep"};
    error.clear();
    EXPECT_FALSE(anim::scanAnimationDirectory("animations", files, error));
    EXPECT_NE(error.find("не реализовано"), std::string::npos) << error;
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files.front(), "keep");
}

TEST_F(AnimationFixture, PlayerWithoutClipKeepsTimeAndGivesBindPose)
{
    AnimationPlayer player(skeleton);
    EXPECT_EQ(player.clip(), nullptr);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    EXPECT_DOUBLE_EQ(player.duration(), 0.0);
    EXPECT_FALSE(player.playing());

    // Транспорт без клипа время не меняет.
    player.play();
    player.setSpeed(2.0);
    player.setLoop(true);
    player.tick(1.0);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    player.seek(5.0);          // зажим в [0, duration]
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    EXPECT_TRUE(player.playing());
    player.pause();
    EXPECT_FALSE(player.playing());

    // Bind-поза: запись на каждую кость; локальные ориентации и корень ---
    // как у загруженного скелета; мировые ориентации и суставы --- прямая
    // кинематика по дереву (§ 2.2: мир = local * parentWorld).
    std::vector<BonePose> poses;
    player.evaluate(0.0, poses);
    ASSERT_EQ(poses.size(), skeleton.bones.size());
    const size_t root = player.rootBoneIndex();
    ASSERT_LT(root, poses.size());
    EXPECT_EQ(skeleton.bones[root], &skeleton.skeleton);
    EXPECT_EQ(poses[root].position, skeleton.world_root_position);
    EXPECT_TRUE(test::sameRotation(poses[root].worldOrientation, poses[root].localOrientation));

    // Родитель каждой кости --- по дереву скелета.
    const size_t npos = static_cast<size_t>(-1);
    std::vector<size_t> parentOf(skeleton.bones.size(), npos);
    for (size_t index = 0; index < skeleton.bones.size(); ++index)
        for (const skel::Bone& child : skeleton.bones[index]->get_child())
        {
            const auto found = skeleton.bone_names.find(child.get_id());
            ASSERT_NE(found, skeleton.bone_names.end());
            parentOf[found->second] = index;
        }
    ASSERT_EQ(parentOf[root], npos);

    for (size_t index = 0; index < poses.size(); ++index)
    {
        SCOPED_TRACE(skeleton.bones[index]->get_id().c_str());
        EXPECT_TRUE(test::sameRotation(poses[index].localOrientation,
                                       skeleton.bones[index]->get_orientation()));
        EXPECT_TRUE(osg::isFinite(poses[index].position));
        if (parentOf[index] == npos) continue;
        const BonePose& parent = poses[parentOf[index]];
        EXPECT_TRUE(test::sameRotation(poses[index].worldOrientation,
                                       poses[index].localOrientation * parent.worldOrientation));
        EXPECT_LT((poses[index].position -
                   (parent.position + parent.worldOrientation * skeleton.bones[index]->get_length())).length(),
                  1e-9);
    }
}

TEST_F(AnimationFixture, PlayerTransportFollowsClipDuration)
{
    // Клип построен в тесте (загрузчика нет): транспорт плеера работает ---
    // время идёт со скоростью playback, без зацикливания зажимается на длительности.
    AnimationClip clip;
    clip.name = "transport";
    clip.duration = 2.0;

    AnimationPlayer player(skeleton);
    player.setClip(&clip);
    EXPECT_EQ(player.clip(), &clip);
    EXPECT_DOUBLE_EQ(player.duration(), 2.0);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);

    player.play();
    player.tick(0.5);
    EXPECT_DOUBLE_EQ(player.time(), 0.5);
    player.setSpeed(2.0);
    player.tick(0.5);
    EXPECT_DOUBLE_EQ(player.time(), 1.5);
    player.tick(1.0);
    EXPECT_DOUBLE_EQ(player.time(), 2.0);      // зажим на duration
    EXPECT_TRUE(player.playing());

    player.seek(-1.0);
    EXPECT_DOUBLE_EQ(player.time(), 0.0);
    player.seek(3.0);
    EXPECT_DOUBLE_EQ(player.time(), 2.0);

    player.setLoop(true);
    player.setSpeed(1.0);
    player.seek(0.0);
    player.tick(2.5);
    EXPECT_DOUBLE_EQ(player.time(), 0.5);      // по кругу

    player.stop();
    EXPECT_FALSE(player.playing());
    EXPECT_DOUBLE_EQ(player.time(), 0.0);

    // Поза по трекам клипа --- TODO шаблона: пока выдаётся bind-поза.
    std::vector<BonePose> poses;
    player.evaluate(1.0, poses);
    ASSERT_EQ(poses.size(), skeleton.bones.size());
    const size_t spine = boneIndexOf("typeV_Spine");
    EXPECT_TRUE(test::sameRotation(poses[spine].localOrientation,
                                   skeleton.bones[spine]->get_orientation()));
}

TEST_F(AnimationFixture, SourceCapturesBindPoseAndReturnsToIt)
{
    test::SpyAdapter adapter(skeleton);
    AnimationSource source(skeleton, adapter);

    // Bind-поза захвачена при создании.
    ASSERT_EQ(source.bindOrientations().size(), skeleton.bones.size());
    EXPECT_EQ(source.bindRootPosition(), skeleton.world_root_position);
    for (size_t index = 0; index < skeleton.bones.size(); ++index)
        EXPECT_TRUE(test::sameRotation(source.bindOrientations()[index],
                                       skeleton.bones[index]->get_orientation()));

    // Кадр и применение позы по времени в шаблоне ничего не пишут.
    EXPECT_FALSE(source.update(1.0 / 60.0));
    source.applyAt(1.0);
    EXPECT_EQ(adapter.samples, 0u);
    EXPECT_EQ(adapter.invalidations, 0u);

    // Поза скелета изменена (как это сделала бы запись позы Ragdoll).
    const size_t spine = boneIndexOf("typeV_Spine");
    const Quatd turned = test::rot('z', 0.5 * std::numbers::pi);
    skeleton.bones[spine]->set_orientation(turned);
    skeleton.world_root_position += Vec3d(1.0, 2.0, 3.0);
    EXPECT_FALSE(test::sameRotation(skeleton.bones[spine]->get_orientation(),
                                    source.bindOrientations()[spine]));

    // Возврат в bind-позу: ориентации и корень восстановлены, плеер остановлен,
    // отсчёты адаптера сброшены (скачок позы не попадёт в скорости).
    source.player().play();
    source.resetToBind();
    for (size_t index = 0; index < skeleton.bones.size(); ++index)
        EXPECT_TRUE(test::sameRotation(skeleton.bones[index]->get_orientation(),
                                       source.bindOrientations()[index]));
    EXPECT_EQ(skeleton.world_root_position, source.bindRootPosition());
    EXPECT_FALSE(source.player().playing());
    EXPECT_DOUBLE_EQ(source.player().time(), 0.0);
    EXPECT_EQ(adapter.invalidations, 1u);
    EXPECT_EQ(adapter.samples, 0u);
}
