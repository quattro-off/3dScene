#include "testUtils.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "chainPosition.h"
#include <osg/mathCompat.h>

// Адаптер скелета (спецификация § 8, § 10): мировые преобразования костей, поза тел,
// отсчёты позы и запись физической позы в Skeleton.

namespace
{
    using osg::Quatd;
    using osg::Vec3d;
    using ragdoll::BodyTransform;

    // Разность положений и угол между ориентациями не больше tolerance.
    void expectSamePose(const BodyTransform& actual, const BodyTransform& expected, double tolerance)
    {
        EXPECT_NEAR((actual.position - expected.position).length(), 0.0, tolerance)
            << actual.position << " vs " << expected.position;
        EXPECT_NEAR(test::rotationBetween(actual.orientation, expected.orientation), 0.0, tolerance);
    }

    std::vector<BodyTransform> allBoneTransforms(const ragdoll::SkeletonAdapter& adapter)
    {
        std::vector<BodyTransform> transforms;
        for (uint32_t index = 0; index < adapter.boneCount(); ++index)
        {
            BodyTransform transform;
            adapter.boneTransform(index, transform);
            transforms.push_back(transform);
        }
        return transforms;
    }

    // Тело, которому принадлежит кость: ближайшая управляющая кость на пути к корню.
    size_t bodyOfBone(const skel::Skeleton& skeleton, const ragdoll::SkeletonMapping& mapping, uint32_t index)
    {
        for (const uint32_t bone : skeleton.chains[index])
            if (mapping.isDriverBone(bone)) return mapping.bodyOfDriver(bone);
        return mapping.rootBody();
    }
}

TEST_F(TypeVFixture, BindPoseMatchesAppendixA)
{
    // Высоты суставов bind pose --- приложение A.1 спецификации.
    const char* bones[] = {"typeV_Pelvis", "typeV_Spine", "typeV_Spine1", "typeV_Spine2",
                           "typeV_Neck", "typeV_Head", "typeV_HeadNub", "typeV_L_UpperArm",
                           "typeV_L_Forearm", "typeV_L_Hand", "typeV_L_Calf", "typeV_L_Foot",
                           "typeV_L_Toe0"};
    const double heights[] = {0.915, 0.965, 1.111, 1.263, 1.476, 1.548, 1.734, 1.418,
                              1.276, 1.179, 0.482, 0.092, 0.009};
    for (size_t i = 0; i < std::size(bones); ++i)
        EXPECT_NEAR(bindTransformOf(bones[i]).position[1], heights[i], 1.0e-3) << bones[i];

    // Правая сторона зеркальна левой относительно средней плоскости.
    const char* pairs[][2] = {{"typeV_L_UpperArm", "typeV_R_UpperArm"},
                              {"typeV_L_Forearm", "typeV_R_Forearm"},
                              {"typeV_L_Hand", "typeV_R_Hand"},
                              {"typeV_L_Thigh", "typeV_R_Thigh"},
                              {"typeV_L_Calf", "typeV_R_Calf"},
                              {"typeV_L_Foot", "typeV_R_Foot"}};
    for (const auto& pair : pairs)
    {
        const Vec3d left = bindTransformOf(pair[0]).position;
        const Vec3d right = bindTransformOf(pair[1]).position;
        // Точность координат файла --- 1e-6, поэтому допуски ниже не имеют смысла.
        EXPECT_NEAR(left[0], right[0], 1.0e-5) << pair[0];
        EXPECT_NEAR(left[1], right[1], 1.0e-5) << pair[0];
        EXPECT_NEAR(left[2], -right[2], 1.0e-5) << pair[0];
        EXPECT_LT(left[2], 0.0) << pair[0] << " lies on the left (-Z)";
    }
}

TEST_F(TypeVFixture, BoneTransformsMatchProjectForwardKinematics)
{
    // Независимая проверка: прямая кинематика проекта (skel::ChainFk) по цепочкам
    // Skeleton::chains даёт те же мировые преобразования, что и адаптер.
    skel::ChainFk fk(skeleton.bones, skeleton.world_root_position);
    for (uint32_t index = 0; index < adapter->boneCount(); ++index)
    {
        BodyTransform transform;
        ASSERT_TRUE(adapter->boneTransform(index, transform));
        const std::string name(skeleton.bones[index]->get_id().c_str());
        ASSERT_LT(index, skeleton.chains.size()) << name;

        const ed::vector<uint32_t>& chain = skeleton.chains[index];
        fk.reset(chain.size(), skeleton.world_root_position);
        const Vec3d position = fk.world_position(chain, 0);
        const Quatd orientation = fk.world_orientation(chain, 0);

        EXPECT_NEAR((transform.position - position).length(), 0.0, 1.0e-9) << name;
        for (const Vec3d& axis : {Vec3d(1.0, 0.0, 0.0), Vec3d(0.0, 1.0, 0.0), Vec3d(0.0, 0.0, 1.0)})
            EXPECT_NEAR(((transform.orientation * axis) - (orientation * axis)).length(), 0.0, 1.0e-9) << name;
    }
}

TEST_F(TypeVFixture, BoneAccessorsFollowSkeletonIndices)
{
    EXPECT_EQ(adapter->boneCount(), skeleton.bones.size());
    EXPECT_EQ(adapter->boneCount(), 75u);

    BodyTransform transform;
    EXPECT_FALSE(adapter->boneTransform(static_cast<uint32_t>(adapter->boneCount()), transform));
    EXPECT_FALSE(adapter->bindBoneTransform(static_cast<uint32_t>(adapter->boneCount()), transform));
    EXPECT_EQ(adapter->boneIndex("typeV_Head"), 7u);
    EXPECT_EQ(adapter->boneIndex("no such bone"), ragdoll::SkeletonMapping::noBone);

    ASSERT_TRUE(adapter->boneTransform(0, transform));
    // Корневая кость: её смещение прибавляется без поворота и равно нулю.
    EXPECT_NEAR((transform.position - skeleton.world_root_position).length(), 0.0, 1.0e-12);
}

TEST_F(TypeVFixture, TracksPoseSourceChanges)
{
    // Источник позы повернул скелет вокруг корня и сдвинул его: текущая поза
    // изменилась, bind pose --- нет.
    const Vec3d offset(1.0, 0.25, -0.5);
    const Quatd turn(0.7, Vec3d(0.0, 1.0, 0.0));
    const BodyTransform rootBefore = transformOf("RootNode");
    const BodyTransform headBefore = bindTransformOf("typeV_Head");

    // Мировой поворот ориентации в записи osgMath --- справа.
    skeleton.bones[0]->set_orientation(skeleton.bones[0]->get_orientation() * turn);
    skeleton.world_root_position += offset;

    expectSamePose(transformOf("RootNode"), {rootBefore.position + offset, rootBefore.orientation * turn},
                   1.0e-9);
    expectSamePose(transformOf("typeV_Head"),
                   {rootBefore.position + offset + turn * (headBefore.position - rootBefore.position),
                    headBefore.orientation * turn}, 1.0e-9);
    expectSamePose(bindTransformOf("typeV_Head"), headBefore, 1.0e-12);
}

TEST_F(TypeVFixture, BodyPoseRoundTripLeavesSkeletonUnchanged)
{
    // Запись только что прочитанной позы тел ничего не меняет в скелете.
    const ragdoll::SkeletonPose pose = adapter->readPose();
    ASSERT_EQ(pose.size(), 16u);

    const std::vector<BodyTransform> before = allBoneTransforms(*adapter);
    adapter->writePose(pose);
    const std::vector<BodyTransform> after = allBoneTransforms(*adapter);

    for (uint32_t index = 0; index < adapter->boneCount(); ++index)
        expectSamePose(after[index], before[index], 1.0e-9);
}

TEST_F(TypeVFixture, BodyPosePlacesFramesOnDriverJoints)
{
    // Положение тела --- сустав управляющей кости. Для рамки bindWorld оси тела
    // совпадают с осями мира, для segment ось Y смотрит на дистальный сустав.
    const ragdoll::SkeletonPose pose = adapter->readPose();
    ASSERT_EQ(pose.size(), profile.bodies.size());
    for (size_t body = 0; body < profile.bodies.size(); ++body)
    {
        const ragdoll::BodySettings& settings = profile.bodies[body];
        const BodyTransform driver = bindTransformOf(settings.driver.c_str());
        const BodyTransform tip = bindTransformOf(settings.tip.c_str());
        EXPECT_NEAR((pose[body].position - driver.position).length(), 0.0, 1.0e-12) << settings.id;
        EXPECT_GT((tip.position - driver.position).length(), 0.01) << settings.id;

        if (settings.frame == ragdoll::BodyFrame::Segment)
        {
            EXPECT_NEAR(((pose[body].orientation * Vec3d(0.0, 1.0, 0.0)) - settings.segment).length(), 0.0,
                        1.0e-12) << settings.id;
            // Ось сгибания Z --- s x f.
            Vec3d flexion = settings.segment ^ profile.forward;
            static_cast<void>(flexion.normalize());
            EXPECT_NEAR(((pose[body].orientation * Vec3d(0.0, 0.0, 1.0)) - flexion).length(), 0.0, 1.0e-9)
                << settings.id;
        }
        else
        {
            EXPECT_NEAR(test::rotationBetween(pose[body].orientation, Quatd()), 0.0, 1.0e-12) << settings.id;
        }
    }
}

TEST_F(TypeVFixture, WritePoseMovesWholeSkeletonRigidly)
{
    // Все тела повёрнуты вокруг таза и сдвинуты: каждая кость проходит через то же
    // движение, жёстко привязанные кости следуют за своими телами.
    const std::vector<BodyTransform> before = allBoneTransforms(*adapter);

    const Quatd rotation(0.6, Vec3d(0.0, 0.0, 1.0));
    const Vec3d offset(0.8, -0.3, 0.2);
    const Vec3d pivot = bindTransformOf("typeV_Pelvis").position;
    adapter->writePose(rigidlyMoved(rotation, pivot, offset));

    const std::vector<BodyTransform> after = allBoneTransforms(*adapter);
    for (size_t index = 0; index < before.size(); ++index)
    {
        SCOPED_TRACE(index);
        const BodyTransform expected{rotation * (before[index].position - pivot) + pivot + offset,
                                     before[index].orientation * rotation};
        expectSamePose(after[index], expected, 1.0e-9);
    }
}

TEST_F(TypeVFixture, WritePoseChangesOnlyDriverAndRootOrientations)
{
    // Длины костей и локальные ориентации жёстко привязанных костей не меняются (§ 8.3).
    std::vector<Quatd> localBefore;
    std::vector<Vec3d> lengths;
    for (const skel::Bone* bone : skeleton.bones)
    {
        localBefore.push_back(bone->get_orientation());
        lengths.push_back(bone->get_length());
    }

    const Quatd rotation(0.5, Vec3d(0.3, 0.8, 0.5));
    adapter->writePose(rigidlyMoved(rotation, Vec3d(0.0, 1.0, 0.0), Vec3d(1.0, 0.0, 0.0)));

    const uint32_t root = adapter->boneIndex("RootNode");
    for (uint32_t index = 0; index < adapter->boneCount(); ++index)
    {
        const skel::Bone& bone = *skeleton.bones[index];
        EXPECT_NEAR((bone.get_length() - lengths[index]).length(), 0.0, 1.0e-12) << index;
        if (mapping.isDriverBone(index) || index == root) continue;
        EXPECT_NEAR(test::rotationBetween(bone.get_orientation(), localBefore[index]), 0.0, 1.0e-12)
            << std::string(bone.get_id().c_str());
    }
}

TEST_F(TypeVFixture, WritePoseMovesArmRigidlyAboutShoulder)
{
    // Рука как целое повёрнута вокруг сустава плеча: все кости тел плеча, предплечья
    // и кисти проходят через то же движение, остальной скелет не меняется. Поза
    // кинематически согласована: суставы тел лежат там, куда их приводит прямая
    // кинематика скелета.
    const std::vector<BodyTransform> before = allBoneTransforms(*adapter);

    ragdoll::SkeletonPose pose = adapter->readPose();
    const Quatd rotation(0.4, Vec3d(0.0, 0.0, 1.0));
    const Vec3d shoulder = pose[profile.bodyIndex("UpperArm_L")].position;
    for (const char* moved : {"UpperArm_L", "Forearm_L", "Hand_L"})
    {
        ragdoll::BodyTransform& body = pose[profile.bodyIndex(moved)];
        body.position = shoulder + rotation * (body.position - shoulder);
        body.orientation = body.orientation * rotation;
    }
    adapter->writePose(pose);

    const std::vector<BodyTransform> after = allBoneTransforms(*adapter);
    for (size_t index = 0; index < before.size(); ++index)
    {
        SCOPED_TRACE(index);
        const size_t body = bodyOfBone(skeleton, mapping, static_cast<uint32_t>(index));
        const bool inArm = body == profile.bodyIndex("UpperArm_L") || body == profile.bodyIndex("Forearm_L") ||
                           body == profile.bodyIndex("Hand_L");
        if (!inArm)
        {
            expectSamePose(after[index], before[index], 1.0e-9);
            continue;
        }
        expectSamePose(after[index], {shoulder + rotation * (before[index].position - shoulder),
                                      before[index].orientation * rotation}, 1.0e-9);
    }
}

TEST_F(TypeVFixture, WritePoseIgnoresWrongPoseSize)
{
    const std::vector<BodyTransform> before = allBoneTransforms(*adapter);

    ragdoll::SkeletonPose tooShort = rigidlyMoved(Quatd(1.0, Vec3d(0.0, 1.0, 0.0)), Vec3d(),
                                                  Vec3d(3.0, 3.0, 3.0));
    tooShort.pop_back();
    adapter->writePose(ragdoll::SkeletonPose{});
    adapter->writePose(tooShort);

    const std::vector<BodyTransform> after = allBoneTransforms(*adapter);
    for (size_t index = 0; index < before.size(); ++index) expectSamePose(after[index], before[index], 1.0e-12);
}

TEST_F(TypeVFixture, MotionNeedsTwoSamples)
{
    ragdoll::SkeletonMotion motion;
    EXPECT_FALSE(adapter->readMotion(motion));

    adapter->samplePose(0.0);
    EXPECT_FALSE(adapter->readMotion(motion));

    // Время, не превосходящее предыдущего отсчёта, игнорируется.
    adapter->samplePose(0.0);
    adapter->samplePose(-1.0);
    EXPECT_FALSE(adapter->readMotion(motion));

    skeleton.world_root_position += Vec3d(0.0, 0.0, 0.1);
    adapter->samplePose(1.0 / 60.0);
    ASSERT_TRUE(adapter->readMotion(motion));
    EXPECT_EQ(motion.linear.size(), 16u);
    EXPECT_EQ(motion.angular.size(), 16u);

    // Сброс кэша отбрасывает отсчёты.
    adapter->invalidatePoseCache();
    EXPECT_FALSE(adapter->readMotion(motion));
}

TEST_F(TypeVFixture, LinearVelocityFollowsRootMotion)
{
    // Скелет движется как целое: центр масс каждого тела движется с той же скоростью.
    const Vec3d velocity(1.5, 0.0, -0.25);
    const double deltaTime = 1.0 / 60.0;

    adapter->samplePose(10.0);
    skeleton.world_root_position += velocity * deltaTime;
    adapter->samplePose(10.0 + deltaTime);

    ragdoll::SkeletonMotion motion;
    ASSERT_TRUE(adapter->readMotion(motion));
    for (size_t body = 0; body < motion.linear.size(); ++body)
    {
        EXPECT_NEAR((motion.linear[body] - velocity).length(), 0.0, 1.0e-9) << profile.bodies[body].id;
        EXPECT_NEAR(motion.angular[body].length(), 0.0, 1.0e-9) << profile.bodies[body].id;
    }
}

TEST_F(TypeVFixture, AngularVelocityFollowsRootRotation)
{
    // Скелет поворачивается вокруг корня: угловая скорость всех тел одна, линейная
    // скорость --- скорость центра масс тела, а не его сустава.
    const double angle = 0.1;
    const double deltaTime = 1.0 / 50.0;
    const Quatd rotation(angle, Vec3d(0.0, 1.0, 0.0));

    adapter->samplePose(2.0);
    const ragdoll::SkeletonPose before = adapter->readPose();
    const Vec3d pivot = transformOf("RootNode").position;
    skeleton.bones[0]->set_orientation(skeleton.bones[0]->get_orientation() * rotation);
    adapter->samplePose(2.0 + deltaTime);

    ragdoll::SkeletonMotion motion;
    ASSERT_TRUE(adapter->readMotion(motion));
    const Vec3d omega(0.0, angle / deltaTime, 0.0);
    for (size_t body = 0; body < motion.angular.size(); ++body)
    {
        const Vec3d centerBefore = before[body].position +
                                   before[body].orientation * profile.bodies[body].centerOfMass;
        const Vec3d centerAfter = pivot + rotation * (centerBefore - pivot);
        EXPECT_NEAR((motion.angular[body] - omega).length(), 0.0, 1.0e-9) << profile.bodies[body].id;
        EXPECT_NEAR((motion.linear[body] - (centerAfter - centerBefore) / deltaTime).length(), 0.0, 1.0e-9)
            << profile.bodies[body].id;
    }
}

TEST_F(TypeVFixture, AngularVelocityFollowsLimbMotion)
{
    // Повёрнуто только плечо (вокруг своей локальной оси Z): вращаются тела плеча,
    // предплечья и кисти, остальные неподвижны.
    const double angle = 0.2;
    const double deltaTime = 0.02;
    const BodyTransform armBefore = transformOf("typeV_L_UpperArm");

    adapter->samplePose(4.0);
    skel::Bone& arm = boneRef("typeV_L_UpperArm");
    arm.set_orientation(Quatd(angle, Vec3d(0.0, 0.0, 1.0)) * arm.get_orientation());
    adapter->samplePose(4.0 + deltaTime);

    ragdoll::SkeletonMotion motion;
    ASSERT_TRUE(adapter->readMotion(motion));
    const Vec3d axis = armBefore.orientation * Vec3d(0.0, 0.0, 1.0);
    const Vec3d omega = axis * (angle / deltaTime);
    for (const char* moved : {"UpperArm_L", "Forearm_L", "Hand_L"})
    {
        const size_t body = profile.bodyIndex(moved);
        EXPECT_NEAR((motion.angular[body] - omega).length(), 0.0, 1.0e-9) << moved;
    }
    for (const char* still : {"Pelvis", "Chest", "Head", "Thigh_R", "UpperArm_R"})
    {
        const size_t body = profile.bodyIndex(still);
        EXPECT_NEAR(motion.angular[body].length(), 0.0, 1.0e-9) << still;
        EXPECT_NEAR(motion.linear[body].length(), 0.0, 1.0e-9) << still;
    }
}
