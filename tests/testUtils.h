#pragma once

// Общие помощники тестов: математика поворотов и работа со скелетом.

#include "bone.h"
#include "skeleton.h"
#include "chainPosition.h"
#include <osg/mathCompat.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <ed/string.h>
#include <osg/Quatd>

namespace test
{
    constexpr double kPi = std::numbers::pi;
    constexpr double kDeg = kPi / 180.0;

    // Путь к skeleton.xml: задаётся в main() из argv[1]; по умолчанию ---
    // ../animations/skeleton.xml относительно рабочего каталога (build/).
    ed::string& skeletonPath();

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

    // Загружает skeleton.xml.
    inline bool loadSkeleton(skel::Skeleton& skel)
    {
        return skel.load(skeletonPath());
    }

    // Мировая ориентация кости: локальные ориентации накапливаются от
    // корня («локальная, затем родительская», как в ChainFk).
    inline bool worldOrientationImpl(const skel::Bone& bone, const ed::string& id,
                                     const osg::Quatd& parentWorld, osg::Quatd& result)
    {
        const osg::Quatd world = bone.get_orientation() * parentWorld;

        if (bone.get_id() == id)
        {
            result = world;
            return true;
        }

        for (const auto& child : bone.get_child())
            if (worldOrientationImpl(child, id, world, result)) return true;

        return false;
    }

    inline osg::Quatd worldOrientation(const skel::Skeleton& skel, const ed::string& id)
    {
        osg::Quatd result;
        for (const auto bone : skel.bones)
            if (worldOrientationImpl(*bone, id, osg::Quatd(), result)) break;
        return result;
    }

    // Снимок ориентаций всех костей и перечень изменившихся костей.
    using Pose = std::map<ed::string, osg::Quatd>;

    inline Pose snapshot(const skel::Skeleton& skel)
    {
        Pose pose;
        for (const auto bone : skel.bones) pose[bone->get_id()] = bone->get_orientation();
        return pose;
    }

    // Кости, ориентация которых отличается от pose (в порядке обхода дерева).
    inline ed::string changedBones(const skel::Skeleton& skel, const Pose& pose)
    {
        ed::string names;
        for (const skel::Bone* bone : skel.bones)
        {
            if (sameRotation(pose.at(bone->get_id()), bone->get_orientation())) continue;

            if (!names.empty()) names += ", ";
            names += bone->get_id();
        }
        return names.empty() ? "(none)" : names;
    }

    /* Позиция сустава кости (начала кости) по цепочке скелета – прямой
     * обход (ChainFk). Скелет должен быть загружен. */
    inline osg::Vec3d jointPosition(skel::Skeleton& skel, const ed::string& id)
    {
        const auto& chain = skel.chains.at(skel.bone_names.at(id));
        skel::ChainFk fk;
        fk.init(skel.bones);
        fk.reset(chain.size());
        return fk.world_position(chain, 0);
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
