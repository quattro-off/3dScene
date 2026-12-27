#include "testUtils.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>

#include "animation/animationSkeleton.h"

// Загрузка скелета подсистемой анимации (спецификация Animation v1.0 § 4.6) ---
// единственная реализованная возможность шаблона: файл skeleton.xml и
// COLLADA-документы минимальной структуры, отказ с текстом причины.

namespace
{
    using anim::loadSkeleton;

    // Временный файл с содержимым; удаляется в деструкторе.
    class TempFile
    {
    public:
        explicit TempFile(const std::string& contents)
        {
            static unsigned counter = 0;
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            path_ = std::filesystem::temp_directory_path()
                  / ("scene3d_animation_" + std::to_string(stamp) + "_"
                     + std::to_string(counter++) + ".xml");

            FILE* file = nullptr;
            errno_t opened = fopen_s(&file, path_.string().c_str(), "wb");
            if (opened == 0 && file != nullptr)
            {
                std::fputs(contents.c_str(), file);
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

    // COLLADA-сцена с одним корневым узлом: matrix --- строка матрицы 4x4.
    std::string colladaWithRootMatrix(const std::string& matrix)
    {
        return "<COLLADA><library_visual_scenes><visual_scene>"
               "<node id=\"Root\" type=\"JOINT\"><matrix>" + matrix +
               "</matrix></node>"
               "</visual_scene></library_visual_scenes></COLLADA>";
    }

    constexpr const char* kIdentityMatrix =
        "1 0 0 0  0 1 0 0  0 0 1 0  0 0 0 1";
}

TEST_F(AnimationFixture, SkeletonLoaderLoadsTypeV)
{
    skel::Skeleton loaded;
    std::string error = "not cleared";
    ASSERT_TRUE(loadSkeleton(std::string(test::skeletonPath().c_str()), loaded, error)) << error;
    EXPECT_TRUE(error.empty());

    // Тот же скелет, что грузит Skeleton::load() (фикстура): 75 костей, дерево
    // и карта имён согласованы, данные конечны.
    ASSERT_EQ(loaded.bones.size(), skeleton.bones.size());
    EXPECT_EQ(loaded.bone_names.size(), loaded.bones.size());
    EXPECT_EQ(loaded.bones[0], &loaded.skeleton);
    EXPECT_TRUE(osg::isFinite(loaded.world_root_position));
    for (const skel::Bone* bone : loaded.bones)
    {
        ASSERT_NE(bone, nullptr);
        EXPECT_TRUE(osg::isFinite(bone->get_length())) << bone->get_id().c_str();
        EXPECT_TRUE(osg::isValid(bone->get_orientation())) << bone->get_id().c_str();
        EXPECT_NE(loaded.bone_names.find(bone->get_id()), loaded.bone_names.end());
    }
}

TEST_F(AnimationFixture, SkeletonLoaderLoadsMinimalDocument)
{
    // COLLADA хранит матрицу построчно в столбцово-векторной записи: смещение
    // узла --- четвёртый столбец. Корень со смещением (0, 1, 0) и один дочерний
    // сустав со смещением (0, 0, 1).
    const std::string document =
        "<COLLADA><library_visual_scenes><visual_scene>"
        "<node id=\"Root\" type=\"JOINT\"><matrix>1 0 0 0  0 1 0 1  0 0 1 0  0 0 0 1"
        "</matrix>"
        "<node id=\"Child\" type=\"JOINT\"><matrix>1 0 0 0  0 1 0 0  0 0 1 1  0 0 0 1"
        "</matrix></node>"
        "</node></visual_scene></library_visual_scenes></COLLADA>";
    TempFile file(document);
    ASSERT_TRUE(std::filesystem::exists(file.path())) << file.path();

    skel::Skeleton loaded;
    std::string error;
    ASSERT_TRUE(loadSkeleton(file.path(), loaded, error)) << error;

    ASSERT_EQ(loaded.bones.size(), 2u);
    EXPECT_EQ(loaded.skeleton.get_id(), ed::string("Root"));
    ASSERT_EQ(loaded.skeleton.get_child().size(), 1u);
    EXPECT_EQ(loaded.skeleton.get_child().front().get_id(), ed::string("Child"));
    EXPECT_EQ(loaded.skeleton.get_length(), osg::Vec3d(0.0, 1.0, 0.0));
    EXPECT_EQ(loaded.skeleton.get_child().front().get_length(), osg::Vec3d(0.0, 0.0, 1.0));
    EXPECT_EQ(loaded.bones[1], &loaded.skeleton.get_child().front());
    EXPECT_EQ(loaded.bone_names.find(ed::string("Child"))->second, 1u);
}

TEST_F(AnimationFixture, SkeletonLoaderRejectsMissingFileAndKeepsSceneEmpty)
{
    skel::Skeleton loaded;
    std::string error;
    EXPECT_FALSE(loadSkeleton("no/such/skeleton.xml", loaded, error));
    EXPECT_NE(error.find("не удалось загрузить скелет"), std::string::npos) << error;

    // Объект остаётся пустым: вызывающий видит, что скелета нет.
    EXPECT_TRUE(loaded.bones.empty());
    EXPECT_TRUE(loaded.bone_names.empty());
}

TEST_F(AnimationFixture, SkeletonLoaderRejectsEmptyPath)
{
    skel::Skeleton loaded;
    std::string error;
    EXPECT_FALSE(loadSkeleton("", loaded, error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(loaded.bones.empty());
}

TEST_F(AnimationFixture, SkeletonLoaderRejectsForeignXml)
{
    TempFile file("<root><bone id=\"Root\"/></root>");
    ASSERT_TRUE(std::filesystem::exists(file.path())) << file.path();

    skel::Skeleton loaded;
    std::string error;
    EXPECT_FALSE(loadSkeleton(file.path(), loaded, error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(loaded.bones.empty());
}

TEST_F(AnimationFixture, SkeletonLoaderRejectsIncompleteMatrix)
{
    // В матрице 14 чисел вместо 16: скелет с неполной матрицей некорректен.
    TempFile file(colladaWithRootMatrix("1 0 0 0  0 1 0 0  0 0 1 0  0 0"));
    ASSERT_TRUE(std::filesystem::exists(file.path())) << file.path();

    skel::Skeleton loaded;
    std::string error;
    EXPECT_FALSE(loadSkeleton(file.path(), loaded, error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(loaded.bones.empty());
}

TEST_F(AnimationFixture, SkeletonLoaderReplacesPreviousContentOnReload)
{
    // Повторная загрузка в тот же объект заменяет скелет (контракт Skeleton::load).
    TempFile file(colladaWithRootMatrix(kIdentityMatrix));
    ASSERT_TRUE(std::filesystem::exists(file.path())) << file.path();

    skel::Skeleton loaded;
    std::string error;
    ASSERT_TRUE(loadSkeleton(std::string(test::skeletonPath().c_str()), loaded, error)) << error;
    ASSERT_TRUE(loadSkeleton(file.path(), loaded, error)) << error;
    EXPECT_EQ(loaded.bones.size(), 1u);
    EXPECT_EQ(loaded.bone_names.size(), 1u);

    // Неудачная загрузка тоже не оставляет прежнего скелета.
    EXPECT_FALSE(loadSkeleton("no/such/skeleton.xml", loaded, error));
    EXPECT_TRUE(loaded.bones.empty());
}
