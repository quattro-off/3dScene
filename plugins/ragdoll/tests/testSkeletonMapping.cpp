#include "testUtils.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

// Соответствие костей скелета typeV и физических тел (спецификация § 9.2).

namespace
{
    using ragdoll::SkeletonMapping;

    // Таблица § 9.2: тело, управляющая кость, жёстко привязанные кости.
    struct Row
    {
        const char* body;
        const char* driver;
        std::set<std::string> attached;
    };

    std::vector<Row> typeVTable()
    {
        const auto fingers = [](const char* side)
        {
            std::set<std::string> bones;
            for (int finger = 0; finger < 5; ++finger)
            {
                const std::string base = std::string("typeV_") + side + "_Finger" + char('0' + finger);
                bones.insert(base);
                bones.insert(base + "1");
                bones.insert(base + "2");
                bones.insert(base + "Nub");
            }
            return bones;
        };

        return {
            {"Pelvis", "typeV_Pelvis", test::boneNames({"RootNode", "typeV"})},
            {"LowerSpine", "typeV_Spine", {}},
            {"Chest", "typeV_Spine1", test::boneNames({"typeV_Spine2", "typeV_Neck",
                                                       "typeV_L_Clavicle", "typeV_R_Clavicle"})},
            {"Head", "typeV_Head", test::boneNames({"typeV_HeadNub"})},
            {"UpperArm_L", "typeV_L_UpperArm", test::boneNames({"typeV_LUpArmTwist", "typeV_LUpArmTwist1"})},
            {"Forearm_L", "typeV_L_Forearm", test::boneNames({"typeV_L_ForeTwist", "typeV_L_ForeTwist1"})},
            {"Hand_L", "typeV_L_Hand", fingers("L")},
            {"UpperArm_R", "typeV_R_UpperArm", test::boneNames({"typeV_RUpArmTwist", "typeV_RUpArmTwist1"})},
            {"Forearm_R", "typeV_R_Forearm", test::boneNames({"typeV_R_ForeTwist", "typeV_R_ForeTwist1"})},
            {"Hand_R", "typeV_R_Hand", fingers("R")},
            {"Thigh_L", "typeV_L_Thigh", {}},
            {"Calf_L", "typeV_L_Calf", {}},
            {"Foot_L", "typeV_L_Foot", test::boneNames({"typeV_L_Toe0", "typeV_L_Toe0Nub"})},
            {"Thigh_R", "typeV_R_Thigh", {}},
            {"Calf_R", "typeV_R_Calf", {}},
            {"Foot_R", "typeV_R_Foot", test::boneNames({"typeV_R_Toe0", "typeV_R_Toe0Nub"})},
        };
    }
}

TEST_F(TypeVFixture, MappingCoversEveryBoneExactlyOnce)
{
    ASSERT_TRUE(mapping.isValid());
    EXPECT_EQ(mapping.bodyCount(), 16u);
    EXPECT_EQ(mapping.rootBody(), profile.bodyIndex("Pelvis"));

    std::set<uint32_t> covered;
    size_t attachedCount = 0;
    for (size_t body = 0; body < mapping.bodyCount(); ++body)
    {
        const auto id = static_cast<ragdoll::RagdollBodyId>(body);
        const uint32_t driver = mapping.driverBone(id);
        EXPECT_LT(driver, skeleton.bones.size()) << body;
        EXPECT_TRUE(mapping.isDriverBone(driver)) << body;
        EXPECT_EQ(mapping.bodyOfDriver(driver), body);
        EXPECT_NE(mapping.tipBone(id), SkeletonMapping::noBone) << body;
        covered.insert(driver);

        for (const uint32_t bone : mapping.attachedBones(id))
        {
            EXPECT_FALSE(mapping.isDriverBone(bone)) << body << ": bone " << bone;
            EXPECT_EQ(mapping.bodyOfDriver(bone), SkeletonMapping::npos) << body << ": bone " << bone;
            covered.insert(bone);
            ++attachedCount;
        }
    }

    // 16 управляющих и 59 жёстко привязанных костей (§ 9.2).
    EXPECT_EQ(attachedCount, 59u);
    EXPECT_EQ(covered.size(), 75u);
    EXPECT_EQ(covered.size(), skeleton.bones.size());
}

TEST_F(TypeVFixture, MappingMatchesTypeVTable)
{
    for (const Row& row : typeVTable())
    {
        const size_t body = profile.bodyIndex(row.body);
        ASSERT_NE(body, ragdoll::RagdollProfile::npos) << row.body;
        const auto id = static_cast<ragdoll::RagdollBodyId>(body);

        EXPECT_EQ(std::string(skeleton.bones[mapping.driverBone(id)]->get_id().c_str()), row.driver) << row.body;
        EXPECT_EQ(test::boneNames(skeleton, mapping.attachedBones(id)), row.attached) << row.body;
        EXPECT_LT(mapping.tipBone(id), skeleton.bones.size()) << row.body;
    }
}

TEST_F(TypeVFixture, MappingTipsAreTheDistalJoints)
{
    const char* tips[][2] = {
        {"Pelvis", "typeV_Spine"}, {"LowerSpine", "typeV_Spine1"}, {"Chest", "typeV_Neck"},
        {"Head", "typeV_HeadNub"}, {"UpperArm_L", "typeV_L_Forearm"}, {"Forearm_L", "typeV_L_Hand"},
        {"Hand_L", "typeV_L_Finger2Nub"}, {"Thigh_L", "typeV_L_Calf"}, {"Calf_L", "typeV_L_Foot"},
        {"Foot_L", "typeV_L_Toe0"},
    };
    for (const auto& tip : tips)
    {
        const auto body = static_cast<ragdoll::RagdollBodyId>(profile.bodyIndex(tip[0]));
        EXPECT_EQ(std::string(skeleton.bones[mapping.tipBone(body)]->get_id().c_str()), tip[1]) << tip[0];
    }
}

TEST_F(TypeVFixture, MappingRejectsUnknownDriver)
{
    ragdoll::RagdollProfile broken = profile;
    broken.bodies[profile.bodyIndex("Head")].driver = "typeV_NoHead";
    SkeletonMapping candidate;
    std::string error;
    EXPECT_FALSE(SkeletonMapping::build(skeleton, broken, candidate, error));
    EXPECT_NE(error.find("typeV_NoHead"), std::string::npos) << error;
    EXPECT_FALSE(candidate.isValid());
}

TEST_F(TypeVFixture, MappingRejectsSharedDriver)
{
    ragdoll::RagdollProfile broken = profile;
    broken.bodies[profile.bodyIndex("LowerSpine")].driver = broken.bodies[profile.bodyIndex("Pelvis")].driver;
    SkeletonMapping candidate;
    std::string error;
    EXPECT_FALSE(SkeletonMapping::build(skeleton, broken, candidate, error));
    EXPECT_NE(error.find("same driver"), std::string::npos) << error;
}

TEST_F(TypeVFixture, MappingRejectsBrokenJointTree)
{
    // У головы появляется второй родитель, у бедра пропадает родитель: дерево распадается.
    ragdoll::RagdollProfile broken = profile;
    broken.joints[2].child = "Thigh_L";
    SkeletonMapping candidate;
    std::string error;
    EXPECT_FALSE(SkeletonMapping::build(skeleton, broken, candidate, error));
    EXPECT_FALSE(error.empty());
}

TEST_F(TypeVFixture, MappingRejectsTipOfAnotherBody)
{
    ragdoll::RagdollProfile broken = profile;
    broken.bodies[profile.bodyIndex("Thigh_L")].tip = "typeV_R_Calf";
    SkeletonMapping candidate;
    std::string error;
    EXPECT_FALSE(SkeletonMapping::build(skeleton, broken, candidate, error));
    EXPECT_NE(error.find("typeV_R_Calf"), std::string::npos) << error;
}

TEST_F(TypeVFixture, MappingRejectsJointAcrossTheBoneTree)
{
    // Плечо не может следовать за тазом: его кость лежит под грудной клеткой.
    ragdoll::RagdollProfile broken = profile;
    broken.joints[3].parent = "Pelvis";
    SkeletonMapping candidate;
    std::string error;
    EXPECT_FALSE(SkeletonMapping::build(skeleton, broken, candidate, error));
    EXPECT_NE(error.find("UpperArm_L"), std::string::npos) << error;
}

TEST(SkeletonMapping, EmptyMappingIsInvalid)
{
    SkeletonMapping mapping;
    EXPECT_FALSE(mapping.isValid());
    EXPECT_EQ(mapping.bodyCount(), 0u);
    EXPECT_EQ(mapping.rootBody(), SkeletonMapping::npos);
    EXPECT_EQ(mapping.driverBone(0), SkeletonMapping::noBone);
    EXPECT_EQ(mapping.tipBone(0), SkeletonMapping::noBone);
    EXPECT_TRUE(mapping.attachedBones(0).empty());
    EXPECT_FALSE(mapping.isDriverBone(0));
    EXPECT_EQ(mapping.bodyOfDriver(0), SkeletonMapping::npos);
}
