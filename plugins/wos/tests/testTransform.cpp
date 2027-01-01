#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <numbers>
#include <string>

#include <osg/Matrixd>

// Transform (Classes § 5.2, § 10): положение, ориентация, масштаб; матрица объекта
// в записи osgMath — сначала масштаб, затем поворот, затем перенос.

namespace
{
    osg::Vec3d apply(const osg::Matrixd& matrix, const osg::Vec3d& point)
    {
        return point * matrix;
    }

    // Покомпонентное произведение (масштаб).
    osg::Vec3d scale(const osg::Vec3d& point, const osg::Vec3d& factor)
    {
        return osg::Vec3d(point.x * factor.x, point.y * factor.y, point.z * factor.z);
    }
}

TEST(Transform, DefaultsAreValidAndIdentity)
{
    const wos::Transform transform;
    std::string reason = "not cleared";
    EXPECT_TRUE(transform.validate(&reason));
    EXPECT_TRUE(reason.empty());

    const osg::Matrixd matrix = transform.matrix();
    EXPECT_EQ(apply(matrix, osg::Vec3d(1.0, 2.0, 3.0)), osg::Vec3d(1.0, 2.0, 3.0));
    EXPECT_EQ(matrix.getTrans(), osg::Vec3d(0.0, 0.0, 0.0));
}

TEST(Transform, MatrixScalesThenRotatesThenTranslates)
{
    wos::Transform transform;
    transform.position = osg::Vec3d(10.0, 20.0, 30.0);
    transform.scale = osg::Vec3d(2.0, 3.0, 4.0);
    transform.rotation = test::rot('y', std::numbers::pi / 2.0);
    ASSERT_TRUE(transform.validate());

    const osg::Matrixd matrix = transform.matrix();

    // Начало объекта переносится в position.
    EXPECT_EQ(apply(matrix, osg::Vec3d(0.0, 0.0, 0.0)), transform.position);

    // Точка на оси поворота не поворачивается — только масштабируется и переносится.
    EXPECT_EQ(apply(matrix, osg::Vec3d(0.0, 1.0, 0.0)), osg::Vec3d(10.0, 23.0, 30.0));

    // Точка вдоль X: сначала масштаб (длина 2), затем поворот на 90° вокруг Y —
    // уходит с оси X на ось Z, сохраняя длину 2 (а не 4 — иначе масштаб был бы после
    // поворота).
    const osg::Vec3d turned = apply(matrix, osg::Vec3d(1.0, 0.0, 0.0)) - transform.position;
    EXPECT_NEAR(turned.x, 0.0, 1e-12);
    EXPECT_NEAR(turned.y, 0.0, 1e-12);
    EXPECT_NEAR(std::abs(turned.z), 2.0, 1e-12);

    // То же через матрицу поворота osgMath: масштаб применяется до неё.
    const osg::Matrixd rotation(transform.rotation);
    const osg::Vec3d expected = scale(osg::Vec3d(1.0, 0.0, 0.0), transform.scale) * rotation + transform.position;
    EXPECT_EQ(apply(matrix, osg::Vec3d(1.0, 0.0, 0.0)), expected);
}

TEST(Transform, MatrixMatchesManualCompositionForArbitraryPoint)
{
    wos::Transform transform;
    transform.position = osg::Vec3d(-1.5, 0.75, 2.25);
    transform.scale = osg::Vec3d(0.5, 1.5, 2.5);
    transform.rotation = test::rot('z', 0.7) * test::rot('x', -0.3);

    const osg::Matrixd rotation(transform.rotation);
    const osg::Vec3d point(0.3, -0.7, 1.1);
    const osg::Vec3d expected = scale(point, transform.scale) * rotation + transform.position;
    const osg::Vec3d actual = apply(transform.matrix(), point);
    EXPECT_NEAR((actual - expected).length(), 0.0, 1e-12);
}

TEST(Transform, RejectsNonFiniteAndDegenerateValues)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();

    wos::Transform transform;
    transform.position = osg::Vec3d(nan, 0.0, 0.0);
    std::string reason;
    EXPECT_FALSE(transform.validate(&reason));
    EXPECT_NE(reason.find("position"), std::string::npos) << reason;

    transform = wos::Transform{};
    transform.rotation = osg::Quatd(0.0, 0.0, 0.0, 0.0);
    EXPECT_FALSE(transform.validate(&reason));
    EXPECT_NE(reason.find("rotation"), std::string::npos) << reason;

    transform = wos::Transform{};
    transform.rotation = osg::Quatd(nan, 0.0, 0.0, 1.0);
    EXPECT_FALSE(transform.validate());

    transform = wos::Transform{};
    transform.scale = osg::Vec3d(1.0, 0.0, 1.0);
    EXPECT_FALSE(transform.validate(&reason));
    EXPECT_NE(reason.find("scale"), std::string::npos) << reason;

    transform.scale = osg::Vec3d(1.0, -2.0, 1.0);
    EXPECT_FALSE(transform.validate());

    transform.scale = osg::Vec3d(nan, 1.0, 1.0);
    EXPECT_FALSE(transform.validate());
}

TEST(Transform, NormalizedMakesRotationUnit)
{
    wos::Transform transform;
    transform.rotation = osg::Quatd(0.0, 0.0, 2.0, 2.0);     // поворот на 90° вокруг Z, длина 2√2
    transform.position = osg::Vec3d(1.0, 2.0, 3.0);
    transform.scale = osg::Vec3d(2.0, 2.0, 2.0);
    ASSERT_TRUE(transform.validate());

    const wos::Transform normalized = transform.normalized();
    EXPECT_NEAR(normalized.rotation.length(), 1.0, 1e-12);
    EXPECT_TRUE(test::sameRotation(normalized.rotation, test::rot('z', std::numbers::pi / 2.0)));
    EXPECT_EQ(normalized.position, transform.position);
    EXPECT_EQ(normalized.scale, transform.scale);

    // Оригинал не меняется.
    EXPECT_NEAR(transform.rotation.length(), 2.0 * std::sqrt(2.0), 1e-12);
}
