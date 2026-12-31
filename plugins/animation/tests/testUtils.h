#pragma once

// Общие помощники тестов шаблона подсистемы анимации (спецификация Animation
// v1.0 § 2.4, § 6): фикстура со скелетом, шпион-адаптер, считающий обращения
// к отсчётам позы, сравнение кватернионов.

#include <ed/string.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <osg/Quatd>
#include <osg/Vec3d>

#include <osg/mathCompat.h>
#include "skeleton.h"

#include "ragdoll/ragdollTypes.h"
#include "ragdoll/skeletonAdapter.h"
#include "ragdoll/skeletonMapping.h"

namespace test
{
    // Путь к skeleton.xml: задаётся в main() из argv[1]; по умолчанию файл
    // ищется рядом с исполняемым файлом, как и у приложения.
    ed::string& skeletonPath();

    // Поворот вокруг оси X, Y или Z на угол (радианы).
    inline osg::Quatd rot(char axis, double angle)
    {
        const double v[3] = {axis == 'x' ? 1.0 : 0.0,
                             axis == 'y' ? 1.0 : 0.0,
                             axis == 'z' ? 1.0 : 0.0};
        return osg::Quatd(angle, osg::Vec3d(v[0], v[1], v[2]));
    }

    // Две ориентации — одна и та же (кватернионы могут отличаться знаком).
    inline bool sameRotation(const osg::Quatd& a, const osg::Quatd& b)
    {
        return std::abs(a.w() * b.w() + a.x() * b.x() +
                        a.y() * b.y() + a.z() * b.z()) > 1.0 - 1e-12;
    }

    // Скелет typeV из skeleton.xml (75 костей).
    class AnimationFixture : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            ASSERT_TRUE(skeleton.load(skeletonPath()));
        }

        // Индекс кости в Skeleton::bones по идентификатору.
        size_t boneIndexOf(const char* id) const
        {
            const auto found = skeleton.bone_names.find(ed::string(id));
            EXPECT_NE(found, skeleton.bone_names.end()) << id;
            return found != skeleton.bone_names.end() ? found->second : 0;
        }

        skel::Skeleton skeleton;
    };

    // Шпион-адаптер: считает вызовы samplePose() и invalidatePoseCache().
    // Остальные методы --- заглушки. SkeletonAdapter --- только заголовочный
    // интерфейс (абстрактный класс), линковка ragdoll_core не нужна.
    class SpyAdapter : public ragdoll::SkeletonAdapter
    {
    public:
        explicit SpyAdapter(const skel::Skeleton& skeleton) : skeleton_(skeleton) {}

        const skel::Skeleton& skeleton() const override { return skeleton_; }
        size_t boneCount() const override { return skeleton_.bones.size(); }
        bool boneTransform(uint32_t, ragdoll::BodyTransform&) const override { return false; }
        bool bindBoneTransform(uint32_t, ragdoll::BodyTransform&) const override { return false; }
        uint32_t boneIndex(const char*) const override { return ragdoll::SkeletonMapping::noBone; }
        bool setProfile(const ragdoll::RagdollProfile&, std::string& error) override
        {
            error = "шпион-адаптер: профиль не требуется";
            return false;
        }
        ragdoll::SkeletonPose readPose() const override { return {}; }
        void samplePose(double) override { ++samples; }
        bool readMotion(ragdoll::SkeletonMotion&) const override { return false; }
        void writePose(const ragdoll::SkeletonPose&) override {}
        void invalidatePoseCache() override { ++invalidations; }

        size_t samples = 0;         // вызовы samplePose()
        size_t invalidations = 0;   // вызовы invalidatePoseCache()

    private:
        const skel::Skeleton& skeleton_;
    };
} // namespace test

// TEST_F собирает имя класса теста из идентификатора без пространства имён.
using AnimationFixture = test::AnimationFixture;
