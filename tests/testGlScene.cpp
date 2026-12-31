#include "glScene.h"

#include "testUtils.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <vector>

namespace
{
    using glscene::Mat4;
    using glscene::Vec3;

    // Произведение матрицы на однородную точку: clip = m * (x, y, z, 1).
    std::array<float, 4>  clip(const Mat4& m, float x, float y, float z)
    {
        return {m.m[0] * x + m.m[4] * y + m.m[8] * z + m.m[12],
                m.m[1] * x + m.m[5] * y + m.m[9] * z + m.m[13],
                m.m[2] * x + m.m[6] * y + m.m[10] * z + m.m[14],
                m.m[3] * x + m.m[7] * y + m.m[11] * z + m.m[15]};
    }

    // Точка после матрицы модели (без деления: у модели w = 1).
    Vec3   point(const Mat4& m, float x, float y, float z)
    {
        const std::array<float, 4> c = clip(m, x, y, z);
        return {c[0], c[1], c[2]};
    }

    // Та же точка рендерера в типе osgMath.
    osg::Vec3d   toVec3d(const Vec3& v)
    {
        return osg::Vec3d(v.x, v.y, v.z);
    }

    // Расстояние между float-точкой рендерера и double-точкой osgMath.
    double   distance(const Vec3& actual, const osg::Vec3d& expected)
    {
        return (toVec3d(actual) - expected).length();
    }

    float   dot(const Vec3& a, const Vec3& b)
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    struct BoxMesh
    {
        std::vector<float>          vertices;      // 4 числа на вершину: xyz и яркость
        std::vector<unsigned int>   indices;

        BoxMesh()
        {
            glscene::detail::MakeBox(vertices, indices);
        }

        // Вершина corner грани face.
        Vec3   corner(int face, int corner_index) const
        {
            const std::size_t offset = (static_cast<std::size_t>(face) * 4 + static_cast<std::size_t>(corner_index)) * 4;
            return {vertices[offset], vertices[offset + 1], vertices[offset + 2]};
        }

        float   brightness(int face) const
        {
            return vertices[static_cast<std::size_t>(face) * 16 + 3];
        }
    };

    // Нормаль треугольника по правилу правой руки.
    Vec3   normal(const Vec3& a, const Vec3& b, const Vec3& c)
    {
        return glscene::Cross(b - a, c - a);
    }

    // Произвольная рамка: поворот и начало не по осям координат.
    osg::Matrixd   turned_frame()
    {
        osg::Matrixd frame(test::rot('y', 0.6) * test::rot('z', -0.3));
        frame.setTrans(osg::Vec3d(1.5, -0.25, 2.0));
        return frame;
    }
} // namespace

// Шесть граней, у каждой свои четыре вершины и два треугольника; индексы в пределах меша.
TEST(BoxMesh, SixFacesWithOwnVertices)
{
    const BoxMesh box;

    EXPECT_EQ(box.vertices.size(), 6u * 4u * 4u);
    EXPECT_EQ(box.indices.size(), 6u * 6u);

    for (const unsigned int index : box.indices)
        ASSERT_LT(index, box.vertices.size() / 4);
}

// Вершины каждой грани лежат на кубе от -1 до 1: по оси грани - на её стороне, по остальным - в углах.
TEST(BoxMesh, VerticesLieOnUnitCube)
{
    const BoxMesh box;

    for (const glscene::detail::BoxFace& face : glscene::detail::kBoxFaces)
    {
        const int face_index = static_cast<int>(&face - glscene::detail::kBoxFaces);

        for (int corner_index = 0; corner_index < 4; ++corner_index)
        {
            const Vec3 v = box.corner(face_index, corner_index);
            const float coordinates[3] = {v.x, v.y, v.z};

            for (int axis = 0; axis < 3; ++axis)
            {
                // По оси грани вершина на её стороне, по остальным - в углу: ±1.
                if (axis == face.axis)
                    EXPECT_FLOAT_EQ(coordinates[axis], face.positive ? 1.0f : -1.0f)
                        << "face " << face_index << ", corner " << corner_index << ", axis " << axis;
                else
                    EXPECT_FLOAT_EQ(std::abs(coordinates[axis]), 1.0f)
                        << "face " << face_index << ", corner " << corner_index << ", axis " << axis;
            }
        }
    }
}

// Обход треугольников против часовой стрелки, если смотреть на грань снаружи:
// нормаль по правилу правой руки смотрит из центра куба наружу.
TEST(BoxMesh, TrianglesAreWoundOutward)
{
    const BoxMesh box;

    for (int face = 0; face < 6; ++face)
    {
        const Vec3 a = box.corner(face, 0);
        const Vec3 b = box.corner(face, 1);
        const Vec3 c = box.corner(face, 2);
        const Vec3 d = box.corner(face, 3);

        // Грань невырожденная, и нормаль каждого треугольника смотрит от центра куба наружу:
        // для куба с центром в начале координат она образует острый угол с вершиной грани.
        const float normal_length = glscene::Length(normal(a, b, c));
        EXPECT_GT(normal_length, 1.0f);

        EXPECT_GT(dot(normal(a, b, c), a), 0.0f) << "face " << face << ", triangle a-b-c";
        EXPECT_GT(dot(normal(a, c, d), a), 0.0f) << "face " << face << ", triangle a-c-d";
    }
}

// Затенение граней в осях модели, как у моделей в Minecraft: верх светлее переда и зада,
// те светлее боков, низ темнее всех.
TEST(BoxMesh, BrightnessFixedInModelAxes)
{
    const BoxMesh box;

    const auto face_by = [&box](int axis, bool positive)
    {
        for (int face = 0; face < 6; ++face)
        {
            const glscene::detail::BoxFace& f = glscene::detail::kBoxFaces[face];
            if (f.axis == axis && f.positive == positive)
                return box.brightness(face);
        }
        return -1.0f;
    };

    for (const bool positive : {true, false})
    {
        EXPECT_GT(face_by(1, true), face_by(0, positive)) << "top is lighter than front and back";
        EXPECT_GT(face_by(0, positive), face_by(2, positive)) << "front and back are lighter than sides";
        EXPECT_GT(face_by(2, positive), face_by(1, false)) << "sides are lighter than bottom";
    }
}

// Матрица osgMath в записи OpenGL: точка рамки p переходит в p * matrix.
TEST(ToMat4, PointGoesWhereOsgMathSendsIt)
{
    const osg::Matrixd frame = turned_frame();
    const Mat4 matrix = glscene::ToMat4(frame);

    // Начало рамки - в переносе матрицы.
    EXPECT_LT(distance(point(matrix, 0.0f, 0.0f, 0.0f), frame.getTrans()), 1e-6);

    // Оси рамки и произвольная точка.
    for (const osg::Vec3d& local : {osg::Vec3d(1.0, 0.0, 0.0), osg::Vec3d(0.0, 1.0, 0.0),
                                    osg::Vec3d(0.0, 0.0, 1.0), osg::Vec3d(0.3, -0.7, 1.1)})
    {
        const Vec3 actual = point(matrix, static_cast<float>(local.x()), static_cast<float>(local.y()),
                                  static_cast<float>(local.z()));
        EXPECT_LT(distance(actual, local * frame), 1e-6);
    }
}

// Матрица модели: углы куба (±1) переходят в center ± halfSize в осях рамки,
// а рамка переносит их в оси мира.
TEST(ModelInFrame, CornersOfUnitCube)
{
    const osg::Matrixd frame = turned_frame();
    const osg::Vec3d center(0.2, 1.5, -0.3);
    const osg::Vec3d halfSize(0.1, 0.05, 0.2);

    const Mat4 model = glscene::ModelInFrame(frame, center, halfSize);

    for (const int sx : {-1, 1})
        for (const int sy : {-1, 1})
            for (const int sz : {-1, 1})
            {
                const osg::Vec3d expected = (center + osg::Vec3d(halfSize.x() * sx, halfSize.y() * sy,
                                                                 halfSize.z() * sz)) * frame;
                const Vec3 actual = point(model, static_cast<float>(sx), static_cast<float>(sy),
                                          static_cast<float>(sz));
                EXPECT_LT(distance(actual, expected), 1e-5) << sx << ' ' << sy << ' ' << sz;
            }
}

// Проекция прохода от первого лица: глубина оружия сжата в начало диапазона (ближняя
// плоскость остаётся на -1, дальняя не доходит до +1), поле зрения и стороны - как у камеры,
// стоящей в начале координат и смотрящей вдоль +X.
TEST(FirstPersonProjection, DepthSqueezedAndCameraLooksAlongX)
{
    const float fovy = 1.0f;
    const float aspect = 1.6f;

    const Mat4 view = glscene::LookAt(osg::Vec3d(0.0, 0.0, 0.0), osg::Vec3d(1.0, 0.0, 0.0),
                                      osg::Vec3d(0.0, 1.0, 0.0));
    const Mat4 view_projection = glscene::Renderer::FirstPersonProjection(fovy, aspect) * view;

    // Глубина точки на расстоянии d перед камерой - в нормализованных координатах.
    const auto depth = [&view_projection](float d)
    {
        const std::array<float, 4> c = clip(view_projection, d, 0.0f, 0.0f);
        return c[2] / c[3];
    };

    // Ближняя плоскость прохода (5 мм) - на -1, дальняя (10 м) - в начале диапазона глубины,
    // а не на +1: остальное остаётся миру.
    EXPECT_NEAR(depth(0.005f), -1.0f, 1e-5);
    EXPECT_NEAR(depth(10.0f), -0.98f, 1e-5);
    EXPECT_GT(depth(0.3f), -1.0f);
    EXPECT_LT(depth(0.3f), -0.98f);

    // Поле зрения: на расстоянии 1 точка на краю угла - на краю экрана.
    const float tan_half = std::tan(fovy * 0.5f);
    EXPECT_NEAR(clip(view_projection, 1.0f, tan_half, 0.0f)[1], 1.0f, 1e-5);
    EXPECT_NEAR(clip(view_projection, 1.0f, 0.0f, tan_half * aspect)[0], 1.0f, 1e-5);
}
