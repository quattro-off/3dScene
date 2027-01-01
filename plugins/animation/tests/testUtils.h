#pragma once

// Общие помощники тестов подсистемы анимации (спецификация Animation v1.0
// § 6): фикстура со скелетом, пути к тестовым файлам, шпион-адаптер,
// считающий обращения к отсчётам позы, временные файлы и каталоги,
// сравнение кватернионов.

#include <ed/string.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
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
    // Путь к skeleton.xml: задаётся в main() из argv[1]; по умолчанию ---
    // ../animations/skeleton.xml относительно рабочего каталога (build/).
    ed::string& skeletonPath();

    // Путь к эталонному клипу animations/Stand_Idle_Short.anim: задаётся в
    // main() из argv[2]. Тесты по реальным клипам пропускаются, если файла нет
    // (переданный аргументом, он проверяется тестом FilesFromArgumentsExist).
    std::string& clipPath();

    // Путь к тестовому бленд-спейсу animations/bs_move_simple.lua: задаётся
    // в main() из argv[3].
    std::string& blendPath();

    // Пути переданы аргументами командной строки (CTest), а не взяты по
    // умолчанию: исчезнувший файл тогда — ошибка набора тестов.
    bool& clipArgumentGiven();
    bool& blendArgumentGiven();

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

    // Уникальное имя во временном каталоге: метка времени и счётчик.
    inline std::filesystem::path uniqueTempPath(const char* prefix, const char* suffix)
    {
        static unsigned counter = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        return std::filesystem::temp_directory_path()
             / (std::string(prefix) + std::to_string(stamp) + "_" + std::to_string(counter++) + suffix);
    }

    // Временный файл с содержимым (текст или байты); удаляется в деструкторе.
    class TempFile
    {
    public:
        explicit TempFile(const std::string& contents, const char* extension = ".xml")
            : path_(uniqueTempPath("scene3d_animation_", extension))
        {
            FILE* file = nullptr;
            errno_t opened = fopen_s(&file, path_.string().c_str(), "wb");
            if (opened == 0 && file != nullptr)
            {
                std::fwrite(contents.data(), 1, contents.size(), file);
                std::fclose(file);
            }
        }

        ~TempFile() { std::error_code ec; std::filesystem::remove(path_, ec); }

        TempFile(const TempFile&) = delete;
        TempFile& operator=(const TempFile&) = delete;

        std::string path() const { return path_.string(); }

    private:
        std::filesystem::path path_;
    };

    // Временный каталог; удаляется в деструкторе вместе с содержимым.
    class TempDirectory
    {
    public:
        TempDirectory() : path_(uniqueTempPath("scene3d_animation_dir_", ""))
        {
            std::error_code ec;
            std::filesystem::create_directories(path_, ec);
        }

        ~TempDirectory() { std::error_code ec; std::filesystem::remove_all(path_, ec); }

        TempDirectory(const TempDirectory&) = delete;
        TempDirectory& operator=(const TempDirectory&) = delete;

        std::string path() const { return path_.string(); }

        // Полный путь к элементу каталога.
        std::string file(const char* name) const { return (path_ / name).string(); }

        // Файл внутри каталога (по умолчанию пустой).
        void makeFile(const char* name, const std::string& contents = std::string()) const
        {
            const std::filesystem::path filePath = path_ / name;
            if (!filePath.parent_path().empty())
            {
                std::error_code ec;
                std::filesystem::create_directories(filePath.parent_path(), ec);
            }
            FILE* file = nullptr;
            errno_t opened = fopen_s(&file, filePath.string().c_str(), "wb");
            if (opened == 0 && file != nullptr)
            {
                std::fwrite(contents.data(), 1, contents.size(), file);
                std::fclose(file);
            }
        }

        void makeDirectory(const char* name) const
        {
            std::error_code ec;
            std::filesystem::create_directories(path_ / name, ec);
        }

    private:
        std::filesystem::path path_;
    };
} // namespace test

// TEST_F собирает имя класса теста из идентификатора без пространства имён.
using AnimationFixture = test::AnimationFixture;
