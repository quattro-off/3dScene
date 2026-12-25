#pragma once

// Общие помощники тестов подсистемы анимации (спецификация Animation v1.0 § 6):
// фикстура со скелетом, шпион-адаптер, записывающий вызовы samplePose(),
// конструкторы клипов и сравнение кватернионов.

#include <ed/string.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <numbers>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "mathCompat.h"
#include "skeleton.h"

#include "animation/animationLoader.h"
#include "animation/animationTypes.h"

#include "ragdoll/ragdollTypes.h"
#include "ragdoll/skeletonAdapter.h"
#include "ragdoll/skeletonMapping.h"

namespace test
{
    // Путь к skeleton.xml: задаётся в main() из argv[1]; по умолчанию файл
    // ищется рядом с исполняемым файлом, как и у приложения.
    ed::string& skeletonPath();

    // Записывает текстовый файл с указанным именем во временный каталог
    // и возвращает его путь.
    inline std::string writeTempFile(const std::string& name, const std::string& content)
    {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / name;
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << content;
        return path.string();
    }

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

    // Угол между ориентациями, радианы (0 — совпадают, знак кватерниона не важен).
    inline double rotationBetween(const osg::Quatd& a, const osg::Quatd& b)
    {
        osg::Quatd relative = a.conj() * b;
        osg::normalize(relative);
        double angle = 0.0;
        osg::Vec3d axis;
        relative.getRotate(angle, axis);
        return angle > std::numbers::pi ? 2.0 * std::numbers::pi - angle : angle;
    }

    // Ориентации совпадают покомпонентно (кватернионы хранятся как есть).
    inline void expectSameQuat(const osg::Quatd& a, const osg::Quatd& b, double tolerance = 1e-9)
    {
        EXPECT_NEAR(a.x(), b.x(), tolerance);
        EXPECT_NEAR(a.y(), b.y(), tolerance);
        EXPECT_NEAR(a.z(), b.z(), tolerance);
        EXPECT_NEAR(a.w(), b.w(), tolerance);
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

        // Загрузка должна быть отклонена: false, ошибка содержит фрагмент,
        // клип не меняется (спецификация § 6.2).
        void expectClipRejected(const std::string& fileName, const std::string& content,
                                const std::string& errorFragment)
        {
            const std::string path = writeTempFile(fileName, content);
            anim::AnimationClip clip;
            clip.name = "unchanged";
            clip.fps = 42;
            anim::Keyframe sentinel;
            sentinel.time = 7.0;
            clip.root = {sentinel};
            clip.duration = 7.0;

            std::string error;
            EXPECT_FALSE(loadAnimationClip(path, skeleton, clip, error)) << fileName;
            EXPECT_NE(error.find(errorFragment), std::string::npos)
                << "ошибка: " << error << " (ожидался фрагмент: " << errorFragment << ")";
            // Клип при ошибке не меняется.
            EXPECT_EQ(clip.name, "unchanged");
            EXPECT_EQ(clip.fps, 42);
            EXPECT_NEAR(clip.duration, 7.0, 1e-12);
            ASSERT_EQ(clip.root.size(), 1u);
            EXPECT_NEAR(clip.root[0].time, 7.0, 1e-12);
            EXPECT_TRUE(clip.tracks.empty());
        }

        skel::Skeleton skeleton;
    };

    // Шпион-адаптер (спецификация Animation § 4.4): записывает время,
    // переданное в samplePose(). Остальные методы — заглушки: AnimationSource
    // их не вызывает. Не требует линковки ragdoll_core: SkeletonAdapter —
    // только заголовочный интерфейс (абстрактный класс).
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
        void samplePose(double time) override { sampleTimes.push_back(time); }
        bool readMotion(ragdoll::SkeletonMotion&) const override { return false; }
        void writePose(const ragdoll::SkeletonPose&) override {}
        void invalidatePoseCache() override {}

        // Время всех вызовов samplePose() по порядку.
        std::vector<double> sampleTimes;

    private:
        const skel::Skeleton& skeleton_;
    };

    // Клип с корневвым треком: смещение 0 → 0.3 м по X за `duration` секунд,
    // линейно (конечная разность позиции корня даёт скорость 0.3 м/с).
    inline anim::AnimationClip makeRootClip(double duration)
    {
        anim::AnimationClip clip;
        clip.name = "root_clip";
        clip.fps = 30;
        anim::Keyframe start;
        start.time = 0.0;
        anim::Keyframe end;
        end.time = duration;
        end.translation = osg::Vec3d(0.3, 0.0, 0.0);
        clip.root = {start, end};
        clip.duration = duration;
        return clip;
    }

    // Клип с треком typeV_Spine: единичная ориентация → поворот на 90° вокруг Z
    // за `duration` секунд.
    inline anim::AnimationClip makeSpineClip(double duration)
    {
        anim::AnimationClip clip;
        clip.name = "spine_clip";
        clip.fps = 30;
        anim::BoneTrack track;
        track.boneId = "typeV_Spine";
        anim::Keyframe start;
        start.time = 0.0;   // единичная
        anim::Keyframe end;
        end.time = duration;
        end.rotation = rot('z', 0.5 * std::numbers::pi);
        track.keys = {start, end};
        clip.tracks = {track};
        clip.duration = duration;
        return clip;
    }
} // namespace test

// TEST_F собирает имя класса теста из идентификатора без пространства имён.
using AnimationFixture = test::AnimationFixture;