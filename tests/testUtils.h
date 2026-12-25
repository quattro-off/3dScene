#pragma once

// Общие помощники тестов: математика поворотов и матрицы.

#include <osg/mathCompat.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <osg/Quatd>

namespace test
{
    constexpr double kPi = std::numbers::pi;
    constexpr double kDeg = kPi / 180.0;

    // Поворот вокруг оси X, Y или Z.
    inline osg::Quatd rot(char axis, double angle)
    {
        const double v[3] = {axis == 'x' ? 1.0 : 0.0,
                             axis == 'y' ? 1.0 : 0.0,
                             axis == 'z' ? 1.0 : 0.0};
        return osg::Quatd(angle, osg::Vec3d(v[0], v[1], v[2]));
    }

    // Одна и та же ориентация (кватернионы могут отличаться знаком).
    inline bool sameRotation(const osg::Quatd& a, const osg::Quatd& b)
    {
        return std::abs(a.w() * b.w() + a.x() * b.x() +
                        a.y() * b.y() + a.z() * b.z()) > 1.0 - 1e-12;
    }

    // Угол между ориентациями в градусах.
    inline double angleBetween(const osg::Quatd& a, const osg::Quatd& b)
    {
        const double d = std::abs(a.w() * b.w() + a.x() * b.x() +
                                  a.y() * b.y() + a.z() * b.z());
        return 2.0 * std::acos(std::clamp(d, 0.0, 1.0)) / kDeg;
    }

    // Для EXPECT_PRED_FORMAT3(test::VecNear, actual, expected, tolerance):
    // вектор не дальше tolerance от ожидаемого.
    inline testing::AssertionResult VecNear(const char* actualExpr, const char* expectedExpr,
                                            const char* toleranceExpr,
                                            const osg::Vec3d& actual, const osg::Vec3d& expected,
                                            double tolerance)
    {
        const double distance = (actual - expected).length();
        if (distance <= tolerance) return testing::AssertionSuccess();

        return testing::AssertionFailure()
               << actualExpr << " = (" << actual.x << ", " << actual.y << ", " << actual.z
               << ") is " << distance << " away from " << expectedExpr << " = ("
               << expected.x << ", " << expected.y << ", " << expected.z
               << "), tolerance " << toleranceExpr << " = " << tolerance;
    }
} // namespace test
