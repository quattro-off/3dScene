#include "testUtils.h"
#include <osg/mathCompat.h>

#include <gtest/gtest.h>

#include <cmath>
#include <random>
#include <osg/Matrixd>

namespace
{
    using osg::Matrixd;
    using osg::Quatd;
    using osg::Vec3d;

    // Применяет поворот к вектору.
    Vec3d rotated(const Quatd& q, double x, double y, double z)
    {
        return q * Vec3d(x, y, z);
    }
} // namespace

TEST(Matrix, Identity)
{
    const Matrixd m;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            EXPECT_NEAR(m(i, j), (i == j) ? 1.0 : 0.0, 1e-12);
}

// В osgMath трансляция хранится в последней строке.
TEST(Matrix, TranslateStoredInBottomRow)
{
    const Matrixd t = Matrixd::translate(1, 2, 3);
    EXPECT_NEAR(t(3, 0), 1, 1e-12);
    EXPECT_NEAR(t(3, 1), 2, 1e-12);
    EXPECT_NEAR(t(3, 2), 3, 1e-12);
}

TEST(Matrix, ScaleStoredOnDiagonal)
{
    const Matrixd s = Matrixd::scale(2, 3, 4);
    EXPECT_NEAR(s(0, 0), 2, 1e-12);
    EXPECT_NEAR(s(1, 1), 3, 1e-12);
    EXPECT_NEAR(s(2, 2), 4, 1e-12);
}

// 90° вокруг X; поворот на этот угол переводит +Y в +Z.
TEST(Matrix, RotateAroundX)
{
    const Matrixd r = Matrixd::rotate(test::kPi / 2, 1.0, 0.0, 0.0);
    EXPECT_NEAR(r(1, 1), 0, 1e-12);
    EXPECT_PRED_FORMAT3(test::VecNear, Vec3d(0, 1, 0) * r, Vec3d(0, 0, 1), 1e-12);
}

// Полное преобразование точки — v * M (= preMult).
TEST(Matrix, PointTransform)
{
    const Matrixd t = Matrixd::translate(1, 2, 3);
    EXPECT_PRED_FORMAT3(test::VecNear, Vec3d(1, 1, 1) * t, Vec3d(2, 3, 4), 1e-12);
}

// В osgMath произведение a * b означает «сначала a, потом b».
TEST(Matrix, ProductOrder)
{
    const Matrixd ts = Matrixd::translate(1, 2, 3) * Matrixd::scale(2, 3, 4);
    EXPECT_PRED_FORMAT3(test::VecNear, Vec3d(1, 1, 1) * ts, Vec3d(4, 9, 16), 1e-12);
    const Matrixd st = Matrixd::scale(2, 3, 4) * Matrixd::translate(1, 2, 3);
    EXPECT_PRED_FORMAT3(test::VecNear, Vec3d(1, 1, 1) * st, Vec3d(3, 5, 7), 1e-12);
}

// Транспонирование переносит трансляцию в последний столбец.
TEST(Matrix, Transpose)
{
    const Matrixd tt = Matrixd::makeTranspose(Matrixd::translate(1, 2, 3));
    EXPECT_NEAR(tt(0, 3), 1, 1e-12);
}

// Трансляция матрицы – последняя строка: positionFromMatrix читает её оттуда,
// positionToMatrix записывает туда.
TEST(Matrix, PositionIsLastRow)
{
    EXPECT_PRED_FORMAT3(test::VecNear, osg::positionFromMatrix(Matrixd::translate(1, 2, 3)),
                        Vec3d(1, 2, 3), 1e-12);

    Matrixd d;
    osg::positionToMatrix(d, Vec3d(0.5, -1.5, 2.5));
    EXPECT_PRED_FORMAT3(test::VecNear, d.getTrans(), Vec3d(0.5, -1.5, 2.5), 1e-12);

    osg::Matrixf f;
    osg::positionToMatrix(f, Vec3d(0.5, -1.5, 2.5));
    EXPECT_PRED_FORMAT3(test::VecNear, f.getTrans(), Vec3d(0.5, -1.5, 2.5), 1e-12);
}

// matrixFromQuat записывает блок поворота как makeRotate и сохраняет
// трансляцию матрицы.
TEST(Matrix, MatrixFromQuatKeepsTranslation)
{
    const Quatd q = test::rot('z', 0.6) * test::rot('y', -0.2);
    const Vec3d probe(0.3, -0.5, 0.8);
    const Vec3d expected = q * probe + Vec3d(1, 2, 3);

    Matrixd d = Matrixd::translate(1, 2, 3);
    osg::matrixFromQuat(d, q);
    EXPECT_PRED_FORMAT3(test::VecNear, d.getTrans(), Vec3d(1, 2, 3), 1e-12);
    EXPECT_PRED_FORMAT3(test::VecNear, probe * d, expected, 1e-12);
    EXPECT_TRUE(test::sameRotation(osg::quatFromMatrix(d), q));

    osg::Matrixf f = osg::Matrixf::translate(1, 2, 3);
    osg::matrixFromQuat(f, q);
    EXPECT_PRED_FORMAT3(test::VecNear, probe * f, expected, 1e-6);
}

// Композиция поворотов вокруг одной оси складывает углы.
TEST(Matrix, SameAxisComposition)
{
    const Matrixd xy = Matrixd::rotate(0.3, Vec3d(1, 0, 0)) * Matrixd::rotate(0.5, Vec3d(1, 0, 0));
    const Matrixd xsum = Matrixd::rotate(0.8, Vec3d(1, 0, 0));
    EXPECT_NEAR(xy(1, 1) - xsum(1, 1), 0, 1e-12);
}

TEST(Quaternion, Identity)
{
    const Quatd id;
    EXPECT_NEAR(id.w(), 1.0, 1e-12);
    EXPECT_NEAR(id.x(), 0.0, 1e-12);
    EXPECT_NEAR(id.y(), 0.0, 1e-12);
    EXPECT_NEAR(id.z(), 0.0, 1e-12);
}

TEST(Quaternion, MatrixToQuaternion)
{
    const double half = test::kPi / 4;   // 45°
    const Quatd q = Matrixd::rotate(test::kPi / 2, 1.0, 0.0, 0.0).getRotate();
    EXPECT_NEAR(q.w(), std::cos(half), 1e-12);
    EXPECT_NEAR(q.x(), std::sin(half), 1e-12);
}

TEST(Quaternion, FromToRotationQuarterTurn)
{
    const double half = test::kPi / 4;   // 45°
    const Quatd qft = osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(0, 1, 0));
    EXPECT_NEAR(qft.w(), std::cos(half), 1e-12);
    EXPECT_NEAR(qft.z(), std::sin(half), 1e-12);
}

// Кватернион -> матрица -> кватернион.
TEST(Quaternion, QuaternionToMatrix)
{
    const Quatd qft = osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(0, 1, 0));

    Matrixd mat;
    qft.get(mat);
    // osgMath хранит транспонированный блок поворота: строки матрицы —
    // базисные векторы повёрнутой системы.
    EXPECT_NEAR(mat(0, 0), 0.0, 1e-12);
    EXPECT_NEAR(mat(0, 1), 1.0, 1e-12);
    EXPECT_NEAR(mat(1, 0), -1.0, 1e-12);

    const Quatd back = mat.getRotate();
    EXPECT_TRUE(test::sameRotation(qft, back));
}

// Кватернион поворачивает вектор так же, как его матрица.
TEST(Quaternion, QuaternionAndMatrixRotateAlike)
{
    const Quatd qft = osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(0, 1, 0));
    Matrixd mat;
    qft.get(mat);

    const Vec3d probe(0.3, -0.5, 0.8);
    EXPECT_PRED_FORMAT3(test::VecNear, qft * probe, probe * mat, 1e-12);
}

// Произведение кватернионов соответствует произведению матриц.
TEST(Quaternion, ProductMatchesMatrixProduct)
{
    const Quatd qx = test::rot('x', test::kPi / 2), qy = test::rot('y', test::kPi / 2);
    Matrixd mxy;
    (qy * qx).get(mxy);   // osgMath: a * b значит «сначала a, потом b»
    EXPECT_NEAR(mxy(0, 0), 0.0, 1e-12);
    EXPECT_NEAR(mxy(2, 0), 1.0, 1e-12);
}

// Композиция: поворот a * b применяет к вектору сначала a, потом b.
TEST(Quaternion, CompositionAppliesLeftThenRight)
{
    const Vec3d probe(0.3, -0.5, 0.8);
    const Quatd qa = test::rot('x', 0.7) * test::rot('z', -1.1);
    const Quatd qb = test::rot('y', 2.0) * test::rot('x', 0.2);
    EXPECT_PRED_FORMAT3(test::VecNear, (qa * qb) * probe, qb * (qa * probe), 1e-12);
}

// Поворот на заданный угол вокруг оси.
TEST(Quaternion, AxisAngle)
{
    const double half = test::kPi / 4;   // 45°
    const Quatd q(test::kPi / 2, Vec3d(1, 0, 0));
    EXPECT_NEAR(q.w(), std::cos(half), 1e-12);
    EXPECT_NEAR(q.x(), std::sin(half), 1e-12);
}

TEST(Quaternion, Inverse)
{
    const Vec3d probe(0.3, -0.5, 0.8);
    const Quatd qa = test::rot('x', 0.7) * test::rot('z', -1.1);
    EXPECT_TRUE(test::sameRotation(qa * qa.inverse(), Quatd()));
    EXPECT_PRED_FORMAT3(test::VecNear, qa.inverse() * (qa * probe), probe, 1e-12);
}

TEST(FromToRotation, ZeroVectorLeavesValueUntouched)
{
    Quatd q(0.5, 0.5, 0.5, 0.5);   // произвольное начальное значение
    const Quatd before = q;

    // Нулевой вектор: поворот не определён, значение не меняется.
    const bool zeroFrom = osg::fromToRotation(Vec3d(), Vec3d(1, 0, 0), q);
    const bool zeroTo = osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(), q);
    EXPECT_FALSE(zeroFrom);
    EXPECT_FALSE(zeroTo);
    EXPECT_EQ(q.w(), before.w());
    EXPECT_EQ(q.x(), before.x());
}

// Совпадающие направления: поворот не нужен.
TEST(FromToRotation, SameDirection)
{
    Quatd q;
    EXPECT_FALSE(osg::fromToRotation(Vec3d(2, 0, 0), Vec3d(3, 0, 0), q));
}

TEST(FromToRotation, QuarterTurnMapsXToY)
{
    Quatd q;
    EXPECT_TRUE(osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(0, 2, 0), q));
    EXPECT_PRED_FORMAT3(test::VecNear, rotated(q, 1, 0, 0), Vec3d(0, 1, 0), 1e-12);
}

// Противоположные направления без предпочтений: ось перпендикулярна обоим.
TEST(FromToRotation, OppositeDirections)
{
    Quatd q;
    EXPECT_TRUE(osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(-2, 0, 0), q));
    EXPECT_PRED_FORMAT3(test::VecNear, rotated(q, 1, 0, 0), Vec3d(-1, 0, 0), 1e-12);
    EXPECT_NEAR(q.w(), 0.0, 1e-9);   // разворот на 180°: половина угла 90°, w = cos(90°) = 0
}

// Предпочтительная ось перпендикулярна направлениям — используется она.
TEST(FromToRotation, PreferredAxisPerpendicular)
{
    Quatd q;
    osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(-1, 0, 0), q, Vec3d(0, 0, 1));
    EXPECT_NEAR(std::abs(q.z()), 1.0, 1e-9);
    EXPECT_PRED_FORMAT3(test::VecNear, rotated(q, 1, 0, 0), Vec3d(-1, 0, 0), 1e-12);
}

// Предпочтительная ось параллельна направлениям — берётся запасная.
TEST(FromToRotation, ParallelPreferredAxisFallsBack)
{
    Quatd q;
    osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(-1, 0, 0), q, Vec3d(1, 0, 0));
    EXPECT_PRED_FORMAT3(test::VecNear, rotated(q, 1, 0, 0), Vec3d(-1, 0, 0), 1e-12);
}

// Почти противоположные направления: результат устойчив.
TEST(FromToRotation, NearlyOppositeStable)
{
    Quatd q;
    osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(-1, 1e-7, 0), q);
    const Vec3d target = Vec3d(-1, 1e-7, 0) / Vec3d(-1, 1e-7, 0).length();
    EXPECT_PRED_FORMAT3(test::VecNear, rotated(q, 1, 0, 0), target, 1e-9);
}

// Поворот зависит только от направлений, а не от длин векторов.
TEST(FromToRotation, IndependentOfVectorLengths)
{
    Quatd q;
    ASSERT_TRUE(osg::fromToRotation(Vec3d(1, 0, 0), Vec3d(0, 2, 0), q));

    const Quatd longVectors = osg::fromToRotation(Vec3d(5, 0, 0), Vec3d(0, 0.1, 0));
    EXPECT_TRUE(test::sameRotation(longVectors, q));
}

// Блок поворота с отражением (такие матрицы бывают у листьев скелета):
// результат – единичный кватернион; для диагонального отражения –
// тождественный поворот.
TEST(QuatFromMatrix, ReflectionGivesNearestRotation)
{
    const Quatd reflection = osg::quatFromMatrix(Matrixd(1, 0, 0, 0,
                                                         0, 1, 0, 0,
                                                         0, 0, -1, 0,
                                                         0, 0, 0, 1));
    EXPECT_NEAR(reflection.length(), 1.0, 1e-12);
    EXPECT_TRUE(test::sameRotation(reflection, Quatd()));
}

// Масштабированная матрица поворота даёт тот же поворот.
TEST(QuatFromMatrix, ScaledMatrixGivesSameRotation)
{
    const Matrixd turn = Matrixd::rotate(0.9, Vec3d(1, 0, 0));
    const Quatd scaled = osg::quatFromMatrix(turn * 3.0);
    const Quatd reference = osg::quatFromMatrix(turn);
    EXPECT_TRUE(test::sameRotation(scaled, reference));
    EXPECT_NEAR(scaled.length(), 1.0, 1e-12);

    // Обе – тот поворот, что задан матрицей.
    EXPECT_TRUE(test::sameRotation(reference, Quatd(0.9, Vec3d(1, 0, 0))));
}

// Матрица в записи osgMath (как makeRotate): поворот на 90° вокруг X,
// трансляция – в последней строке.
TEST(QuatFromMatrix, OsgLayout)
{
    const double c = std::cos(test::kPi / 2), s = std::sin(test::kPi / 2);
    const Quatd q = osg::quatFromMatrix(Matrixd(1, 0, 0, 0,
                                                0, c, s, 0,
                                                0, -s, c, 0,
                                                0, 0, 0, 1));
    EXPECT_NEAR(q.w(), std::cos(test::kPi / 4), 1e-12);
    EXPECT_NEAR(q.x(), std::sin(test::kPi / 4), 1e-12);
}

// Запись матрицы важна: та же матрица, транспонированная к записи osgMath
// (так хранится матрица узла в файле скелета), даёт обратный поворот.
TEST(QuatFromMatrix, TransposedMatrixGivesInverseRotation)
{
    const Quatd q = test::rot('x', 0.7) * test::rot('z', -0.4);
    Matrixd mat;
    q.get(mat);

    EXPECT_TRUE(test::sameRotation(osg::quatFromMatrix(mat), q));
    EXPECT_TRUE(test::sameRotation(osg::quatFromMatrix(Matrixd::makeTranspose(mat)), q.inverse()));
}

// Кватернион -> матрица osgMath -> кватернион: та же ориентация.
TEST(QuatFromMatrix, RoundTripThroughMatrix)
{
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> angle(-test::kPi, test::kPi);

    for (int i = 0; i < 200; ++i)
    {
        const Quatd q = osg::quatFromEuler(angle(rng), angle(rng), angle(rng));
        const Quatd back = osg::quatFromMatrix(Matrixd(q));

        EXPECT_TRUE(test::sameRotation(back, q)) << i;
        EXPECT_NEAR(back.length(), 1.0, 1e-12);
    }
}

// Трансляция матрицы не входит в поворот.
TEST(QuatFromMatrix, TranslationIgnored)
{
    const Quatd q = test::rot('y', 0.8) * test::rot('x', 0.3);
    Matrixd mat(q);
    mat.setTrans(Vec3d(0.3, -1.2, 0.7));

    EXPECT_TRUE(test::sameRotation(osg::quatFromMatrix(mat), q));
}

TEST(Vector, Arithmetic)
{
    const Vec3d a(1, 2, 3), b(4, 5, 6);
    EXPECT_PRED_FORMAT3(test::VecNear, a + b, Vec3d(5, 7, 9), 1e-12);
    EXPECT_PRED_FORMAT3(test::VecNear, a - b, Vec3d(-3, -3, -3), 1e-12);
    EXPECT_PRED_FORMAT3(test::VecNear, a * 2.0, Vec3d(2, 4, 6), 1e-12);
    EXPECT_PRED_FORMAT3(test::VecNear, a / 2.0, Vec3d(0.5, 1, 1.5), 1e-12);
}

TEST(Vector, DotProduct)
{
    EXPECT_NEAR(Vec3d(1, 2, 3) * Vec3d(4, 5, 6), 32, 1e-12);
}

TEST(Vector, CrossProduct)
{
    EXPECT_PRED_FORMAT3(test::VecNear, Vec3d(1, 2, 3) ^ Vec3d(4, 5, 6), Vec3d(-3, 6, -3), 1e-12);
}

TEST(Vector, Length)
{
    EXPECT_NEAR(Vec3d(1, 2, 3).length(), std::sqrt(14.0), 1e-12);
}

TEST(Vector, IsFinite)
{
    EXPECT_TRUE(osg::isFinite(Vec3d(1, 2, 3)));
    EXPECT_FALSE(osg::isFinite(Vec3d(std::nan(""), 0, 0)));
}
