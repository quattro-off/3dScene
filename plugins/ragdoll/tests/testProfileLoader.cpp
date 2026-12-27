#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <string>

// Загрузка профиля (спецификация § 11): разбор XML, проверки § 11.3 и величины,
// вычисляемые по bind pose (§ 10.4, § 10.7).

namespace
{
    // Загружает профиль из текста: файл пишется во временный каталог.
    bool loadText(const std::string& name, const std::string& text,
                  const ragdoll::SkeletonAdapter& adapter, ragdoll::RagdollProfile& profile,
                  std::string& error, std::string& report)
    {
        return ragdoll::loadRagdollProfile(test::writeTempFile(name, text), adapter, profile, error, &report);
    }

    // Соединение parent -> child профиля.
    ragdoll::JointSettings findJoint(const ragdoll::RagdollProfile& profile, const char* parent,
                                     const char* child)
    {
        for (const ragdoll::JointSettings& joint : profile.joints)
            if (joint.parent == parent && joint.child == child) return joint;

        ADD_FAILURE() << "joint " << parent << " -> " << child << " is not in the profile";
        return ragdoll::JointSettings{};
    }

    // Пределы соединения с тремя осями (приложение A.5), градусы.
    void expectLimits(const ragdoll::JointSettings& joint, ragdoll::JointType type,
                      double flexionMin, double flexionMax, double lateralMin, double lateralMax,
                      double twistMin, double twistMax)
    {
        EXPECT_EQ(joint.type, type);
        EXPECT_DOUBLE_EQ(joint.flexionMin, flexionMin);
        EXPECT_DOUBLE_EQ(joint.flexionMax, flexionMax);
        EXPECT_DOUBLE_EQ(joint.lateralMin, lateralMin);
        EXPECT_DOUBLE_EQ(joint.lateralMax, lateralMax);
        EXPECT_DOUBLE_EQ(joint.twistMin, twistMin);
        EXPECT_DOUBLE_EQ(joint.twistMax, twistMax);
    }

    void expectHinge(const ragdoll::JointSettings& joint, ragdoll::HingeBend bend, double low, double high)
    {
        EXPECT_EQ(joint.type, ragdoll::JointType::Hinge);
        EXPECT_EQ(joint.bend, bend);
        EXPECT_DOUBLE_EQ(joint.hingeMin, low);
        EXPECT_DOUBLE_EQ(joint.hingeMax, high);
    }

    // Текст профиля с отношением масс 16 : 1: обе кисти по 0.08 кг, сумма масс
    // сохранена за счёт таза и нижней части позвоночника.
    std::string heavyRatioText()
    {
        std::string text = test::readText(test::profilePathText());
        EXPECT_EQ(test::replaceAll(text, "<mass>0.48</mass>", "<mass>0.08</mass>"), 2u);
        EXPECT_EQ(test::replaceAll(text, "<mass>8.80</mass>", "<mass>9.20</mass>"), 1u);
        EXPECT_EQ(test::replaceAll(text, "<mass>9.01</mass>", "<mass>9.41</mass>"), 1u);
        return text;
    }
}

TEST_F(TypeVFixture, ProfileLoadsForTypeV)
{
    EXPECT_EQ(profile.version, ragdoll::RagdollProfile::formatVersion);
    EXPECT_EQ(profile.status, "provisional");
    EXPECT_EQ(profile.source, "skeleton.xml");
    EXPECT_EQ(profile.bodies.size(), 16u);
    EXPECT_EQ(profile.joints.size(), 15u);
    EXPECT_EQ(profile.disabledCollisionPairs.size(), 2u);

    EXPECT_DOUBLE_EQ(profile.world.totalMass, 80.0);
    EXPECT_DOUBLE_EQ(profile.world.gravity[1], -9.81);
    EXPECT_NEAR(profile.world.fixedTimestep, 1.0 / 60.0, 1.0e-7);
    EXPECT_EQ(profile.world.substeps, 8);
    EXPECT_EQ(profile.world.maxStepsPerFrame, 5);
    EXPECT_DOUBLE_EQ(profile.world.stabilization.confirmationTime, 0.5);
    EXPECT_DOUBLE_EQ(profile.world.stabilization.maxActiveTime, 30.0);
    EXPECT_DOUBLE_EQ(profile.world.maxMassRatio, 10.0);
    EXPECT_TRUE(profile.world.massStabilizationEnabled);

    // Отношения масс не превышают 10 : 1 --- коррекций нет, отчёт содержит только массу.
    EXPECT_EQ(report.find("raised"), std::string::npos) << report;
    EXPECT_NE(report.find("total mass after correction: 80"), std::string::npos) << report;
}

TEST_F(TypeVFixture, SegmentLengthsMatchAppendixA)
{
    const char* bodies[] = {"Pelvis", "LowerSpine", "Chest", "Head", "UpperArm_L", "UpperArm_R",
                            "Forearm_L", "Forearm_R", "Hand_L", "Hand_R", "Thigh_L", "Thigh_R",
                            "Calf_L", "Calf_R", "Foot_L", "Foot_R"};
    const double lengths[] = {0.055, 0.146, 0.365, 0.186, 0.283, 0.283, 0.255, 0.255, 0.184, 0.184,
                              0.439, 0.439, 0.398, 0.398, 0.143, 0.143};
    ASSERT_EQ(std::size(bodies), profile.bodies.size());
    for (size_t i = 0; i < std::size(bodies); ++i)
    {
        const ragdoll::BodySettings& body = profile.bodies[profile.bodyIndex(bodies[i])];
        EXPECT_NEAR(body.segmentLength, lengths[i], 0.6e-3) << bodies[i];
        EXPECT_NEAR(body.segment.length(), 1.0, 1.0e-12) << bodies[i];

        // Сегмент идёт от сустава driver к суставу tip.
        const osg::Vec3d driver = bindTransformOf(body.driver.c_str()).position;
        const osg::Vec3d tip = bindTransformOf(body.tip.c_str()).position;
        EXPECT_NEAR(((driver + body.segment * body.segmentLength) - tip).length(), 0.0, 1.0e-12) << bodies[i];
    }
}

TEST_F(TypeVFixture, MassesFollowAppendixA)
{
    const char* bodies[] = {"Pelvis", "LowerSpine", "Chest", "Head", "UpperArm_L", "Forearm_R", "Hand_L",
                            "Thigh_R", "Calf_L", "Foot_R"};
    const double masses[] = {9.01, 8.80, 21.95, 6.48, 2.24, 1.28, 0.48, 8.00, 3.72, 1.16};
    double total = 0.0;
    for (const ragdoll::BodySettings& body : profile.bodies) total += body.mass;
    ASSERT_NEAR(total, 80.0, 1.0e-9);

    for (size_t i = 0; i < std::size(bodies); ++i)
        EXPECT_DOUBLE_EQ(profile.bodies[profile.bodyIndex(bodies[i])].mass, masses[i]) << bodies[i];

    // Общие параметры тел --- по умолчанию.
    const ragdoll::BodySettings& head = profile.bodies[profile.bodyIndex("Head")];
    EXPECT_DOUBLE_EQ(head.friction, 0.5);
    EXPECT_DOUBLE_EQ(head.restitution, 0.0);
    EXPECT_DOUBLE_EQ(head.linearDamping, 0.02);
    EXPECT_DOUBLE_EQ(head.angularDamping, 0.3);
    EXPECT_DOUBLE_EQ(head.maxLinearVelocity, 30.0);
    EXPECT_FALSE(head.hasInertia);
}

TEST_F(TypeVFixture, BodyFramesComeFromBindPose)
{
    for (const ragdoll::BodySettings& body : profile.bodies)
    {
        // Ориентация рамки тела в bind pose: q_world_body = inverse(boneToBody) * q_world_bone.
        const osg::Quatd& boneOrientation = bindTransformOf(body.driver.c_str()).orientation;
        osg::Quatd frame = body.boneToBody.conj() * boneOrientation;
        osg::normalize(frame);

        if (body.frame == ragdoll::BodyFrame::BindWorld)
        {
            EXPECT_NEAR(test::rotationBetween(frame, osg::Quatd()), 0.0, 1.0e-9) << body.id;
        }
        else
        {
            EXPECT_NEAR(((frame * osg::Vec3d(0.0, 1.0, 0.0)) - body.segment).length(), 0.0, 1.0e-9) << body.id;
            osg::Vec3d flexion = body.segment ^ profile.forward;
            static_cast<void>(flexion.normalize());
            EXPECT_NEAR(((frame * osg::Vec3d(0.0, 0.0, 1.0)) - flexion).length(), 0.0, 1.0e-9) << body.id;
        }

        // Центр масс --- центр коллайдера; капсула занимает весь сегмент.
        osg::Vec3d expected = body.collider.position;
        if (body.collider.type == ragdoll::ColliderType::Capsule)
            expected = osg::Vec3d(0.0, 0.5 * body.segmentLength, 0.0);
        EXPECT_NEAR((body.centerOfMass - expected).length(), 0.0, 1.0e-12) << body.id;
    }

    EXPECT_EQ(profile.bodies[profile.bodyIndex("Pelvis")].frame, ragdoll::BodyFrame::BindWorld);
    EXPECT_EQ(profile.bodies[profile.bodyIndex("UpperArm_L")].frame, ragdoll::BodyFrame::Segment);
}

TEST_F(TypeVFixture, BindPoseFramesMatchTheAdapterPose)
{
    // Рамки тел профиля в bind pose (§ 10.4, § 13.3) --- те же, что читает адаптер
    // скелета в bind pose: по ним строится фильтр self-collision и рамки суставных
    // ограничений. Регрессия: ориентация вычислялась в перепутанном порядке
    // сомножителей (q_world_bone * inverse(boneToBody) вместо inverse(boneToBody) * q_world_bone
    // в столбцовой записи) и получалась повёрнутой относительно рамки тела.
    ASSERT_EQ(profile.bindPose.size(), profile.bodies.size());

    const ragdoll::SkeletonPose pose = adapter->readPose();
    ASSERT_EQ(pose.size(), profile.bindPose.size());
    for (size_t index = 0; index < profile.bodies.size(); ++index)
    {
        const ragdoll::BodySettings& body = profile.bodies[index];
        SCOPED_TRACE(body.id);
        EXPECT_NEAR((profile.bindPose[index].position - pose[index].position).length(), 0.0, 1.0e-12);
        EXPECT_NEAR(test::rotationBetween(profile.bindPose[index].orientation, pose[index].orientation),
                    0.0, 1.0e-9);

        // Ось Y рамки segment направлена вдоль сегмента, рамка bindWorld --- оси мира.
        if (body.frame == ragdoll::BodyFrame::BindWorld)
            EXPECT_NEAR(test::rotationBetween(profile.bindPose[index].orientation, osg::Quatd()), 0.0, 1.0e-9);
        else
            EXPECT_NEAR(((profile.bindPose[index].orientation * osg::Vec3d(0.0, 1.0, 0.0)) - body.segment).length(),
                        0.0, 1.0e-9);
    }
}

TEST_F(TypeVFixture, JointAxesAreAnatomical)
{
    using ragdoll::JointType;
    const osg::Vec3d forward = profile.forward;
    for (const ragdoll::JointSettings& joint : profile.joints)
    {
        const std::string name = joint.parent + " -> " + joint.child;
        EXPECT_NEAR(joint.segment.length(), 1.0, 1.0e-12) << name;
        EXPECT_NEAR(joint.flexionAxis.length(), 1.0, 1.0e-12) << name;

        if (joint.type == JointType::SixDof)
        {
            EXPECT_NEAR(joint.lateralAxis.length(), 1.0, 1.0e-12) << name;
            EXPECT_NEAR(joint.lateralAxis * joint.segment, 0.0, 1.0e-9) << name;
        }
        else
        {
            EXPECT_DOUBLE_EQ(joint.lateralAxis.length(), 0.0) << name;
        }
    }

    // Шарниры: локоть --- s_плеча x forward, колено --- forward x s_бедра.
    osg::Vec3d elbowAxis = profile.bodies[profile.bodyIndex("UpperArm_L")].segment ^ forward;
    osg::Vec3d kneeAxis = forward ^ profile.bodies[profile.bodyIndex("Thigh_R")].segment;
    static_cast<void>(elbowAxis.normalize());
    static_cast<void>(kneeAxis.normalize());
    EXPECT_NEAR((findJoint(profile, "UpperArm_L", "Forearm_L").flexionAxis - elbowAxis).length(), 0.0, 1.0e-9);
    EXPECT_NEAR((findJoint(profile, "Thigh_R", "Calf_R").flexionAxis - kneeAxis).length(), 0.0, 1.0e-9);
}

TEST_F(TypeVFixture, JointLimitsMatchAppendixA)
{
    using ragdoll::HingeBend;
    using ragdoll::JointType;
    expectLimits(findJoint(profile, "Pelvis", "LowerSpine"), JointType::SixDof, -15, 30, -15, 15, -15, 15);
    expectLimits(findJoint(profile, "LowerSpine", "Chest"), JointType::SixDof, -15, 30, -15, 15, -15, 15);
    expectLimits(findJoint(profile, "Chest", "Head"), JointType::SixDof, -45, 45, -40, 40, -60, 60);
    expectLimits(findJoint(profile, "Forearm_L", "Hand_L"), JointType::SixDof, -70, 70, -20, 20, -20, 20);
    expectLimits(findJoint(profile, "Forearm_R", "Hand_R"), JointType::SixDof, -70, 70, -20, 20, -20, 20);
    expectLimits(findJoint(profile, "Pelvis", "Thigh_L"), JointType::SixDof, -15, 110, -20, 40, -30, 30);
    expectLimits(findJoint(profile, "Pelvis", "Thigh_R"), JointType::SixDof, -15, 110, -40, 20, -30, 30);
    expectLimits(findJoint(profile, "Calf_L", "Foot_L"), JointType::SixDof, -50, 20, -20, 20, -10, 10);
    expectLimits(findJoint(profile, "Calf_R", "Foot_R"), JointType::SixDof, -50, 20, -20, 20, -10, 10);

    expectHinge(findJoint(profile, "UpperArm_L", "Forearm_L"), HingeBend::Forward, -40, 110);
    expectHinge(findJoint(profile, "UpperArm_R", "Forearm_R"), HingeBend::Forward, -40, 110);
    expectHinge(findJoint(profile, "Thigh_L", "Calf_L"), HingeBend::Backward, -15, 140);
    expectHinge(findJoint(profile, "Thigh_R", "Calf_R"), HingeBend::Backward, -15, 140);

    for (const char* side : {"L", "R"})
    {
        const std::string name = std::string("UpperArm_") + side;
        const ragdoll::JointSettings& shoulder = findJoint(profile, "Chest", name.c_str());
        EXPECT_EQ(shoulder.type, JointType::SwingTwist) << name;
        EXPECT_DOUBLE_EQ(shoulder.swingHalfAngle, 130.0) << name;
        EXPECT_DOUBLE_EQ(shoulder.twistMin, -90.0) << name;
        EXPECT_DOUBLE_EQ(shoulder.twistMax, 90.0) << name;
    }
}

TEST_F(TypeVFixture, RejectsUnsupportedVersion)
{
    std::string text = test::readText(test::profilePathText());
    ASSERT_EQ(test::replaceAll(text, "version=\"2\"", "version=\"1\""), 1u);

    ragdoll::RagdollProfile rejected;
    std::string error;
    std::string report;
    EXPECT_FALSE(loadText("ragdoll_version.xml", text, *adapter, rejected, error, report));
    EXPECT_NE(error.find("version"), std::string::npos) << error;
    EXPECT_TRUE(rejected.bodies.empty()) << "the profile stays unchanged on failure";
}

TEST_F(TypeVFixture, RejectsMissingRootElement)
{
    std::string text = test::readText(test::profilePathText());
    // Профиль вложен в другой корневой элемент.
    ASSERT_EQ(test::replaceAll(text, "<ragdollProfile ", "<wrapper><ragdollProfile "), 1u);
    ASSERT_EQ(test::replaceAll(text, "</ragdollProfile>", "</ragdollProfile></wrapper>"), 1u);

    ragdoll::RagdollProfile rejected;
    std::string error;
    std::string report;
    EXPECT_FALSE(loadText("ragdoll_root.xml", text, *adapter, rejected, error, report));
EXPECT_NE(error.find("root element"), std::string::npos) << error;
}

TEST_F(TypeVFixture, RejectsMissingFile)
{
    ragdoll::RagdollProfile rejected;
    std::string error;
    EXPECT_FALSE(ragdoll::loadRagdollProfile("no/such/profile.xml", *adapter, rejected, error));
    EXPECT_FALSE(error.empty());
}

TEST_F(TypeVFixture, RejectsMassSumMismatch)
{
    std::string text = test::readText(test::profilePathText());
    ASSERT_EQ(test::replaceAll(text, "<mass>6.48</mass>", "<mass>5.48</mass>"), 1u);

    ragdoll::RagdollProfile rejected;
    std::string error;
    std::string report;
    EXPECT_FALSE(loadText("ragdoll_mass.xml", text, *adapter, rejected, error, report));
    EXPECT_NE(error.find("sum of body masses"), std::string::npos) << error;
}

TEST_F(TypeVFixture, RejectsUnknownDriver)
{
    std::string text = test::readText(test::profilePathText());
    ASSERT_EQ(test::replaceAll(text, "driver=\"typeV_Head\"", "driver=\"typeV_NoHead\""), 1u);

    ragdoll::RagdollProfile rejected;
    std::string error;
    std::string report;
    EXPECT_FALSE(loadText("ragdoll_driver.xml", text, *adapter, rejected, error, report));
    EXPECT_NE(error.find("typeV_NoHead"), std::string::npos) << error;
}

TEST_F(TypeVFixture, RejectsHingeWithoutZero)
{
    // Пределы шарнира должны содержать нуль (§ 12.3).
    std::string text = test::readText(test::profilePathText());
    ASSERT_EQ(test::replaceAll(text, "<limits min=\"-15\" max=\"140\"/>", "<limits min=\"5\" max=\"140\"/>"), 2u);

    ragdoll::RagdollProfile rejected;
    std::string error;
    std::string report;
    EXPECT_FALSE(loadText("ragdoll_hinge.xml", text, *adapter, rejected, error, report));
    EXPECT_NE(error.find("hinge"), std::string::npos) << error;
}

TEST_F(TypeVFixture, RejectsCapsuleLongerThanSegment)
{
    std::string text = test::readText(test::profilePathText());
    ASSERT_EQ(test::replaceAll(text, "<collider type=\"capsule\" radius=\"0.035\"/>",
                               "<collider type=\"capsule\" radius=\"0.2\"/>"), 2u);

    ragdoll::RagdollProfile rejected;
    std::string error;
    std::string report;
    EXPECT_FALSE(loadText("ragdoll_capsule.xml", text, *adapter, rejected, error, report));
    EXPECT_NE(error.find("capsule diameter"), std::string::npos) << error;
}

TEST_F(TypeVFixture, RejectsNotANumber)
{
    std::string text = test::readText(test::profilePathText());
    ASSERT_EQ(test::replaceAll(text, "<fixedTimestep>0.0166667</fixedTimestep>",
                               "<fixedTimestep>sixty</fixedTimestep>"), 1u);

    ragdoll::RagdollProfile rejected;
    std::string error;
    std::string report;
    EXPECT_FALSE(loadText("ragdoll_number.xml", text, *adapter, rejected, error, report));
    EXPECT_NE(error.find("fixedTimestep"), std::string::npos) << error;
}

TEST_F(TypeVFixture, LoadsProfileForSkeletonOutsideBindPose)
{
    // Значения профиля выводятся из bind pose, зафиксированной адаптером при
    // создании, а не из текущей позы: профиль загружается и после того, как
    // Ragdoll или источник позы записали в скелет другую позу, --- и совпадает
    // с профилем для скелета в bind pose.
    skel::Skeleton moved;
    ASSERT_TRUE(moved.load(test::skeletonPath()));
    std::unique_ptr<ragdoll::SkeletonAdapter> movedAdapter = ragdoll::createSkeletonAdapter(moved);
    ASSERT_NE(movedAdapter, nullptr);
    moved.bones[6]->set_orientation(osg::Quatd(0.3, osg::Vec3d(0.0, 1.0, 0.0)));
    moved.world_root_position += osg::Vec3d(1.0, -0.5, 2.0);

    ragdoll::RagdollProfile posed;
    std::string error;
    ASSERT_TRUE(ragdoll::loadRagdollProfile(test::profilePathText(), *movedAdapter, posed, error)) << error;

    ragdoll::RagdollProfile reference;
    std::string report;
    ASSERT_TRUE(ragdoll::loadRagdollProfile(test::profilePathText(), *adapter, reference, error, &report)) << error;
    ASSERT_EQ(posed.bodies.size(), reference.bodies.size());
    for (size_t body = 0; body < posed.bodies.size(); ++body)
    {
        EXPECT_DOUBLE_EQ(posed.bodies[body].segmentLength, reference.bodies[body].segmentLength) << body;
        EXPECT_EQ(posed.bodies[body].segment, reference.bodies[body].segment) << body;
        EXPECT_EQ(posed.bodies[body].centerOfMass, reference.bodies[body].centerOfMass) << body;
        EXPECT_TRUE(test::rotationBetween(posed.bodies[body].boneToBody, reference.bodies[body].boneToBody) < 1e-12)
            << body;
    }
}

TEST_F(TypeVFixture, MassStabilizationRaisesLightBodies)
{
    // Предплечье 1.28 кг против кисти 0.08 кг --- 16 : 1: кисти повышаются до 0.128 кг.
    ragdoll::RagdollProfile loaded;
    std::string error;
    std::string report;
    ASSERT_TRUE(loadText("ragdoll_ratio.xml", heavyRatioText(), *adapter, loaded, error, report)) << error;

    for (const char* hand : {"Hand_L", "Hand_R"})
        EXPECT_NEAR(loaded.bodies[loaded.bodyIndex(hand)].mass, 0.128, 1.0e-9) << hand;
    EXPECT_DOUBLE_EQ(loaded.bodies[loaded.bodyIndex("Forearm_L")].mass, 1.28);
    EXPECT_DOUBLE_EQ(loaded.world.totalMass, 80.0) << "the control sum stays as configured";
    EXPECT_NE(report.find("Hand_L"), std::string::npos) << report;
    EXPECT_NE(report.find("Hand_R"), std::string::npos) << report;
    EXPECT_NE(report.find("total mass after correction: 80.096"), std::string::npos) << report;
}

TEST_F(TypeVFixture, MassStabilizationCanBeDisabled)
{
    std::string text = heavyRatioText();
    ASSERT_EQ(test::replaceAll(text, "enabled=\"true\"", "enabled=\"false\""), 1u);

    ragdoll::RagdollProfile loaded;
    std::string error;
    std::string report;
    ASSERT_TRUE(loadText("ragdoll_ratio_off.xml", text, *adapter, loaded, error, report)) << error;
    EXPECT_DOUBLE_EQ(loaded.bodies[loaded.bodyIndex("Hand_L")].mass, 0.08);
    EXPECT_FALSE(loaded.world.massStabilizationEnabled);
    EXPECT_EQ(report.find("raised"), std::string::npos) << report;
}

TEST_F(TypeVFixture, InertiaOverrideIsRead)
{
    const std::string sphere = "<collider type=\"sphere\" radius=\"0.10\" position=\"0 0.10 0\"/>";
    std::string text = test::readText(test::profilePathText());
    ASSERT_EQ(test::replaceAll(text, sphere, sphere +
                               " <inertia ixx=\"0.01\" ixy=\"0.001\" ixz=\"0\" iyy=\"0.02\" iyz=\"-0.002\" izz=\"0.02\"/>"),
              1u);

    ragdoll::RagdollProfile loaded;
    std::string error;
    std::string report;
    ASSERT_TRUE(loadText("ragdoll_inertia.xml", text, *adapter, loaded, error, report)) << error;
    const ragdoll::BodySettings& head = loaded.bodies[loaded.bodyIndex("Head")];
    ASSERT_TRUE(head.hasInertia);
    EXPECT_DOUBLE_EQ(head.inertia(0, 0), 0.01);
    EXPECT_DOUBLE_EQ(head.inertia(1, 0), 0.001);
    EXPECT_DOUBLE_EQ(head.inertia(0, 1), 0.001);
    EXPECT_DOUBLE_EQ(head.inertia(1, 2), -0.002);
    EXPECT_DOUBLE_EQ(head.inertia(2, 1), -0.002);
    EXPECT_DOUBLE_EQ(head.inertia(2, 2), 0.02);
    EXPECT_FALSE(loaded.bodies[loaded.bodyIndex("Chest")].hasInertia);
}
