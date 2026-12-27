#include "testUtils.h"

#include <gtest/gtest.h>

#include <numbers>

#include "ragdoll/poseConverter.h"

// Преобразования поз (спецификация § 10): анатомические оси, рамки тел, скорости
// по отсчётам, ориентация корня и интерполяция.

namespace
{
    using osg::Quatd;
    using osg::Vec3d;
    using ragdoll::PoseConverter;

    constexpr double pi = std::numbers::pi;

    const Vec3d forward(1.0, 0.0, 0.0);     // персонаж обращён к +X
    const Vec3d up(0.0, 1.0, 0.0);

    Vec3d normalized(Vec3d vector)
    {
        static_cast<void>(vector.normalize());
        return vector;
    }

    double degrees(double value)
    {
        return value * pi / 180.0;
    }

    // Все оси единичные и перпендикулярные друг другу.
    void expectOrthonormal(const ragdoll::AnatomicalAxes& axes)
    {
        EXPECT_NEAR(axes.segment.length(), 1.0, 1e-12);
        EXPECT_NEAR(axes.flexion.length(), 1.0, 1e-12);
        EXPECT_NEAR(axes.lateral.length(), 1.0, 1e-12);
        EXPECT_NEAR(axes.segment * axes.flexion, 0.0, 1e-12);
        EXPECT_NEAR(axes.segment * axes.lateral, 0.0, 1e-12);
        // Оси сгибания и отведения перпендикулярны сегменту, но не друг другу.
    }
}

TEST(PoseConverter, SegmentPointingDownHasPlusZFlexionAxis)
{
    // Бедро в bind pose: s = −Y, f = +X, поэтому s x f = +Z; отведение --- вокруг +X.
    const Vec3d segment(0.0, -1.0, 0.0);
    const ragdoll::AnatomicalAxes axes = PoseConverter::jointAxes(segment, forward, up);
    expectOrthonormal(axes);
    EXPECT_NEAR((axes.segment - segment).length(), 0.0, 1e-12);
    EXPECT_NEAR((axes.flexion - Vec3d(0.0, 0.0, 1.0)).length(), 0.0, 1e-12);
    EXPECT_NEAR((axes.lateral - Vec3d(1.0, 0.0, 0.0)).length(), 0.0, 1e-12);
}

TEST(PoseConverter, SegmentPointingUpHasMinusZFlexionAxis)
{
    // Голова: s = +Y, s x f = Y x X = −Z.
    const ragdoll::AnatomicalAxes axes = PoseConverter::jointAxes(up, forward, up);
    expectOrthonormal(axes);
    EXPECT_NEAR((axes.flexion - Vec3d(0.0, 0.0, -1.0)).length(), 0.0, 1e-12);
}

TEST(PoseConverter, PositiveFlexionMovesTipForward)
{
    const Vec3d segment = normalized(Vec3d(0.1, -0.9, 0.3));
    const ragdoll::AnatomicalAxes axes = PoseConverter::jointAxes(segment, forward, up);
    expectOrthonormal(axes);
    const Vec3d moved = Quatd(0.3, axes.flexion) * axes.segment;
    EXPECT_GT(moved[0] - axes.segment[0], 0.0);
    EXPECT_NEAR(moved.length(), 1.0, 1e-12);
}

TEST(PoseConverter, PositiveLateralMovesTipLeft)
{
    const Vec3d segment = normalized(Vec3d(0.1, -0.9, 0.3));
    const ragdoll::AnatomicalAxes axes = PoseConverter::jointAxes(segment, forward, up);
    const Vec3d moved = Quatd(0.3, axes.lateral) * axes.segment;
    EXPECT_LT(moved[2] - axes.segment[2], 0.0);
}

TEST(PoseConverter, DegenerateSegmentsGiveUsableOrZeroAxes)
{
    // Сегмент, направленный вперёд, параллелен forward: ось сгибания строится по up.
    const ragdoll::AnatomicalAxes forwardSegment = PoseConverter::jointAxes(forward, forward, up);
    EXPECT_NEAR(forwardSegment.flexion.length(), 1.0, 1e-12);
    EXPECT_NEAR(forwardSegment.flexion * forward, 0.0, 1e-12);

    // Нулевой сегмент --- нулевые оси.
    const ragdoll::AnatomicalAxes none = PoseConverter::jointAxes(Vec3d(), forward, up);
    EXPECT_DOUBLE_EQ(none.segment.length(), 0.0);
    EXPECT_DOUBLE_EQ(none.flexion.length(), 0.0);
    EXPECT_DOUBLE_EQ(none.lateral.length(), 0.0);
}

TEST(PoseConverter, HingeAxisFollowsBendDirection)
{
    const Vec3d parent = normalized(Vec3d(0.0, -0.5, -0.866));     // плечо: вниз и наружу
    const Vec3d forwardAxis = PoseConverter::hingeAxis(parent, forward, ragdoll::HingeBend::Forward);
    const Vec3d backwardAxis = PoseConverter::hingeAxis(parent, forward, ragdoll::HingeBend::Backward);
    EXPECT_NEAR(forwardAxis.length(), 1.0, 1e-12);
    EXPECT_NEAR((forwardAxis + backwardAxis).length(), 0.0, 1e-12);

    // Положительный угол вокруг оси bend="forward" уводит конец сегмента вперёд,
    // вокруг оси bend="backward" --- назад.
    EXPECT_GT((Quatd(0.5, forwardAxis) * parent)[0], parent[0]);
    EXPECT_LT((Quatd(0.5, backwardAxis) * parent)[0], parent[0]);
}

TEST_F(TypeVFixture, ElbowFlexionBringsHandToShoulder)
{
    // Функциональная проверка обозначений осей (§ 21.3).
    const ragdoll::BodySettings& upperArm = profile.bodies[profile.bodyIndex("UpperArm_L")];
    const Vec3d shoulder = bindTransformOf("typeV_L_UpperArm").position;
    const Vec3d elbow = bindTransformOf("typeV_L_Forearm").position;
    const Vec3d hand = bindTransformOf("typeV_L_Hand").position;

    const Vec3d axis = PoseConverter::hingeAxis(upperArm.segment, profile.forward, ragdoll::HingeBend::Forward);
    const double before = (hand - shoulder).length();
    const double after = (Quatd(degrees(110.0), axis) * (hand - elbow) + elbow - shoulder).length();
    EXPECT_LT(after, 0.5 * before) << "hand to shoulder: " << before << " -> " << after;
}

TEST_F(TypeVFixture, KneeFlexionBringsHeelToButtock)
{
    const ragdoll::BodySettings& thigh = profile.bodies[profile.bodyIndex("Thigh_L")];
    const Vec3d hip = bindTransformOf("typeV_L_Thigh").position;
    const Vec3d knee = bindTransformOf("typeV_L_Calf").position;
    const Vec3d ankle = bindTransformOf("typeV_L_Foot").position;

    const Vec3d axis = PoseConverter::hingeAxis(thigh.segment, profile.forward, ragdoll::HingeBend::Backward);
    const double before = (ankle - hip).length();
    const double after = (Quatd(degrees(140.0), axis) * (ankle - knee) + knee - hip).length();
    EXPECT_LT(after, 0.6 * before) << "heel to buttock: " << before << " -> " << after;
}

TEST(PoseConverter, SegmentFrameMapsYToSegmentAndZToFlexion)
{
    const Vec3d segment = normalized(Vec3d(0.2, -0.9, 0.1));
    const Quatd orientation = PoseConverter::bodyOrientation(ragdoll::BodyFrame::Segment, segment, forward, up);
    EXPECT_NEAR((orientation * Vec3d(0.0, 1.0, 0.0) - segment).length(), 0.0, 1e-12);

    const ragdoll::AnatomicalAxes axes = PoseConverter::jointAxes(segment, forward, up);
    EXPECT_NEAR((orientation * Vec3d(0.0, 0.0, 1.0) - axes.flexion).length(), 0.0, 1e-12);
    // X = Y x Z: тройка осей правая.
    EXPECT_NEAR((orientation * Vec3d(1.0, 0.0, 0.0) - (axes.segment ^ axes.flexion)).length(), 0.0, 1e-12);
}

TEST(PoseConverter, BindWorldFrameFollowsCharacterAxes)
{
    // forward = +X, up = +Y: рамка совпадает с осями мира.
    Quatd orientation = PoseConverter::bodyOrientation(ragdoll::BodyFrame::BindWorld, up, forward, up);
    EXPECT_NEAR(test::rotationBetween(orientation, Quatd()), 0.0, 1e-12);

    // Персонаж обращён к +Z: X тела = +Z, Y = +Y, Z = X x Y = −X.
    orientation = PoseConverter::bodyOrientation(ragdoll::BodyFrame::BindWorld, up, Vec3d(0.0, 0.0, 1.0), up);
    EXPECT_NEAR((orientation * Vec3d(1.0, 0.0, 0.0) - Vec3d(0.0, 0.0, 1.0)).length(), 0.0, 1e-12);
    EXPECT_NEAR((orientation * up - up).length(), 0.0, 1e-12);
    EXPECT_NEAR((orientation * Vec3d(0.0, 0.0, 1.0) + forward).length(), 0.0, 1e-12);
}

TEST(PoseConverter, BoneToBodyAndBack)
{
    const Vec3d segment = normalized(Vec3d(0.2, -0.9, 0.1));
    const Quatd bone(degrees(70.0), normalized(Vec3d(0.3, 0.5, 0.8)));
    const Quatd toBody = PoseConverter::boneToBody(ragdoll::BodyFrame::Segment, bone, segment, forward, up);

    // q_world_body = inverse(boneToBody) * q_world_bone: ось Y рамки смотрит вдоль сегмента.
    const Quatd bodyOrientation = toBody.conj() * bone;
    EXPECT_NEAR((bodyOrientation * Vec3d(0.0, 1.0, 0.0) - segment).length(), 0.0, 1e-12);

    const ragdoll::BodyTransform body{Vec3d(1.0, 2.0, 3.0), bodyOrientation};
    const ragdoll::BodyTransform restored = PoseConverter::boneFromBody(body, toBody);
    EXPECT_NEAR((restored.position - body.position).length(), 0.0, 1e-12);
    EXPECT_NEAR(test::rotationBetween(restored.orientation, bone), 0.0, 1e-12);
}

TEST(PoseConverter, LinearVelocityIsCenterDifferenceOverTime)
{
    const Vec3d velocity = PoseConverter::linearVelocity(Vec3d(0.0, 0.0, 0.0), Vec3d(1.0, 2.0, 3.0), 0.5);
    EXPECT_NEAR((velocity - Vec3d(2.0, 4.0, 6.0)).length(), 0.0, 1e-12);
    EXPECT_DOUBLE_EQ(PoseConverter::linearVelocity(Vec3d(1.0, 2.0, 3.0), Vec3d(4.0, 5.0, 6.0), 0.0).length(), 0.0);
}

TEST(PoseConverter, AngularVelocityIsRelativeRotationOverTime)
{
    // 90 градусов вокруг Y за 0.5 с.
    const Vec3d quarter = PoseConverter::angularVelocity(Quatd(), Quatd(0.5 * pi, up), 0.5);
    EXPECT_NEAR((quarter - Vec3d(0.0, pi, 0.0)).length(), 0.0, 1e-12);

    // 270 градусов вокруг Z --- это поворот на −90 градусов вокруг Z.
    const Vec3d threeQuarters = PoseConverter::angularVelocity(Quatd(), Quatd(1.5 * pi, Vec3d(0.0, 0.0, 1.0)), 1.0);
    EXPECT_NEAR((threeQuarters + Vec3d(0.0, 0.0, 0.5 * pi)).length(), 0.0, 1e-12);

    // Ось мировая: поворот применяется после прежней ориентации (в записи osgMath --- справа).
    const Quatd before(degrees(60.0), Vec3d(1.0, 0.0, 0.0));
    const Vec3d axis = normalized(Vec3d(1.0, 1.0, 0.0));
    const Quatd now = before * Quatd(0.4, axis);
    const Vec3d expected = axis * 0.4;
    EXPECT_NEAR((PoseConverter::angularVelocity(before, now, 1.0) - expected).length(), 0.0, 1e-9);

    EXPECT_DOUBLE_EQ(PoseConverter::angularVelocity(Quatd(), Quatd(0.5 * pi, up), 0.0).length(), 0.0);
}

TEST(PoseConverter, RootOrientationUndoesBindPose)
{
    const Quatd bind(degrees(110.0), normalized(Vec3d(0.2, 0.9, -0.1)));
    const Quatd world(degrees(30.0), normalized(Vec3d(0.0, 1.0, 0.4)));
    const Quatd root = PoseConverter::rootOrientation(world, bind);

    // q_world_pelvis = q_bind_pelvis * q_RootNode.
    Quatd restored = bind * root;
    osg::normalize(restored);
    EXPECT_NEAR(test::rotationBetween(restored, world), 0.0, 1e-12);
}

TEST(PoseConverter, InterpolateBlendsPositionAndOrientation)
{
    using ragdoll::BodyTransform;
    const BodyTransform previous{Vec3d(0.0, 0.0, 0.0), Quatd()};
    const BodyTransform current{Vec3d(2.0, 0.0, 0.0), Quatd(0.5 * pi, up)};

    const BodyTransform start = PoseConverter::interpolate(previous, current, 0.0);
    const BodyTransform middle = PoseConverter::interpolate(previous, current, 0.5);
    const BodyTransform end = PoseConverter::interpolate(previous, current, 1.0);

    EXPECT_NEAR((start.position - previous.position).length(), 0.0, 1e-12);
    EXPECT_NEAR(test::rotationBetween(start.orientation, previous.orientation), 0.0, 1e-12);
    EXPECT_NEAR((middle.position - Vec3d(1.0, 0.0, 0.0)).length(), 0.0, 1e-12);
    EXPECT_NEAR(test::rotationBetween(middle.orientation, Quatd(0.25 * pi, up)), 0.0, 1e-12);
    EXPECT_NEAR((end.position - current.position).length(), 0.0, 1e-12);
    EXPECT_NEAR(test::rotationBetween(end.orientation, current.orientation), 0.0, 1e-12);

    // Коэффициент за пределами отрезка ограничивается.
    const BodyTransform clamped = PoseConverter::interpolate(previous, current, 2.0);
    EXPECT_NEAR((clamped.position - current.position).length(), 0.0, 1e-12);
}

TEST(PoseConverter, JointFrameIsRightHandedAndSignsAbduction)
{
    // Бедро (s = −Y): рамка X = s, Y = ось сгибания (+Z), Z = X × Y (−X). Анатомическая
    // ось отведения (+X) направлена против оси Z рамки: знак −1.
    const Vec3d segment(0.0, -1.0, 0.0);
    const ragdoll::AnatomicalAxes axes = PoseConverter::jointAxes(segment, forward, up);
    ragdoll::JointFrame frame;
    ASSERT_TRUE(PoseConverter::jointFrame(axes, frame));
    EXPECT_NEAR((frame.twistAxis - segment).length(), 0.0, 1e-12);
    EXPECT_NEAR((frame.flexionAxis - axes.flexion).length(), 0.0, 1e-12);
    EXPECT_NEAR((frame.lateralAxis - (frame.twistAxis ^ frame.flexionAxis)).length(), 0.0, 1e-12);
    EXPECT_EQ(frame.lateralSign, -1);

    // Положительное отведение --- поворот вокруг оси Z рамки, взятой со знаком:
    // конец сегмента уходит влево (к −Z).
    const Vec3d moved = Quatd(0.3, frame.lateralAxis * double(frame.lateralSign)) * frame.twistAxis;
    EXPECT_LT(moved[2], segment[2]);

    // Позвоночник (s = +Y): ось отведения совпадает с осью Z рамки, знак +1.
    const ragdoll::AnatomicalAxes spine = PoseConverter::jointAxes(up, forward, up);
    ASSERT_TRUE(PoseConverter::jointFrame(spine, frame));
    EXPECT_EQ(frame.lateralSign, 1);
    const Vec3d bent = Quatd(0.3, frame.lateralAxis) * frame.twistAxis;
    EXPECT_LT(bent[2], 0.0);        // влево
}

TEST(PoseConverter, JointFrameRejectsLateralAxisAlongFlexion)
{
    // Горизонтальный сегмент под 45 градусов вперёд и влево: ось отведения
    // противоположна оси сгибания --- предел отведения нельзя задать на отдельной
    // оси качания.
    const Vec3d segment = normalized(Vec3d(1.0, 0.0, -1.0));
    const ragdoll::AnatomicalAxes axes = PoseConverter::jointAxes(segment, forward, up);
    ragdoll::JointFrame frame;
    EXPECT_FALSE(PoseConverter::jointFrame(axes, frame));

    // Неопределённые оси (нулевой сегмент).
    EXPECT_FALSE(PoseConverter::jointFrame(PoseConverter::jointAxes(Vec3d(), forward, up), frame));
}

TEST_F(TypeVFixture, JointFramesOfProfileSixDofJointsAreDefined)
{
    // Для каждого соединения sixDof профиля typeV рамка ограничения определена, а ось
    // отведения проецируется на вторую ось качания (§ 12.3).
    size_t checked = 0;
    for (const ragdoll::JointSettings& joint : profile.joints)
    {
        if (joint.type != ragdoll::JointType::SixDof) continue;
        SCOPED_TRACE(joint.parent + " -> " + joint.child);
        ragdoll::JointFrame frame;
        ASSERT_TRUE(ragdoll::PoseConverter::jointFrame({joint.segment, joint.flexionAxis, joint.lateralAxis}, frame));
        EXPECT_NEAR(frame.twistAxis.length(), 1.0, 1e-12);
        EXPECT_NEAR(frame.lateralAxis.length(), 1.0, 1e-12);
        EXPECT_GE(frame.lateralAxis * joint.lateralAxis * frame.lateralSign, 0.0);
        ++checked;
    }
    EXPECT_EQ(checked, 9u);
}
