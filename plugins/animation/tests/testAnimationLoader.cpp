#include "testUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "animation/animationLoader.h"

// Загрузчик клипов (спецификация Animation v1.0 § 3.3, § 6.2): проверка XML
// против скелета, времён кадров и непустоты клипа; сканирование каталога.

namespace
{
    using anim::AnimationClip;
    using anim::loadAnimationClip;
    using anim::scanAnimationDirectory;

    // Валидный клип по § 3.3: корневой трек и трек typeV_Spine.
    constexpr const char* kValidClip = R"xml(<animation version="1" fps="30">
    <root>
        <key time="0.00" tx="0.00" ty="0.00" tz="0.00"/>
        <key time="1.20" tx="0.80" ty="0.00" tz="0.00"/>
    </root>
    <bone id="typeV_Spine">
        <key time="0.00" qx="0.000" qy="0.000" qz="0.000" qw="1.000"/>
        <key time="0.60" qx="0.000" qy="0.000" qz="0.130" qw="0.991"/>
    </bone>
</animation>
)xml";
}

TEST_F(AnimationFixture, ValidClipLoads)
{
    const std::string path = test::writeTempFile("anim_valid_clip.xml", kValidClip);
    AnimationClip clip;
    std::string error;
    ASSERT_TRUE(loadAnimationClip(path, skeleton, clip, error)) << error;

    EXPECT_EQ(clip.name, "anim_valid_clip");      // имя файла без расширения
    EXPECT_EQ(clip.fps, 30);
    EXPECT_NEAR(clip.duration, 1.2, 1e-9);        // максимум времён кадров

    ASSERT_EQ(clip.root.size(), 2u);
    EXPECT_NEAR(clip.root[0].time, 0.0, 1e-12);
    EXPECT_NEAR(clip.root[1].translation[0], 0.8, 1e-12);
    EXPECT_NEAR(clip.root[1].translation[1], 0.0, 1e-12);

    ASSERT_EQ(clip.tracks.size(), 1u);
    EXPECT_EQ(clip.tracks[0].boneId, "typeV_Spine");
    ASSERT_EQ(clip.tracks[0].keys.size(), 2u);
    EXPECT_NEAR(clip.tracks[0].keys[0].rotation.w(), 1.0, 1e-12);
    EXPECT_NEAR(clip.tracks[0].keys[1].rotation.z(), 0.130, 1e-12);
    EXPECT_NEAR(clip.tracks[0].keys[1].rotation.w(), 0.991, 1e-12);
}

TEST_F(AnimationFixture, RootOnlyClipIsValid)
{
    // Клип только с корневым треком — валиден: отклоняется пустой (§ 3.3).
    const std::string path = test::writeTempFile("anim_root_only.xml",
        "<animation version=\"1\">\n"
        "    <root><key time=\"0.50\" tx=\"0.10\" ty=\"0.00\" tz=\"0.00\"/></root>\n"
        "</animation>\n");
    AnimationClip clip;
    std::string error;
    ASSERT_TRUE(loadAnimationClip(path, skeleton, clip, error)) << error;

    EXPECT_TRUE(clip.tracks.empty());
    ASSERT_EQ(clip.root.size(), 1u);
    EXPECT_EQ(clip.fps, 0);                       // fps — необязательный атрибут
    EXPECT_NEAR(clip.duration, 0.5, 1e-12);
}

TEST_F(AnimationFixture, MissingFileIsRejected)
{
    AnimationClip clip;
    std::string error;
    EXPECT_FALSE(loadAnimationClip("no/such/file/anim_missing.xml", skeleton, clip, error));
    EXPECT_NE(error.find("не открылся файл"), std::string::npos) << error;
}

TEST_F(AnimationFixture, UnknownBoneIdIsRejected)
{
    expectClipRejected("anim_unknown_bone.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone id=\"typeV_Nope\">"
        "    <key time=\"0.00\" qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "  </bone>"
        "</animation>",
        "кость не найдена в скелете");
}

TEST_F(AnimationFixture, UnsortedBoneTimesAreRejected)
{
    expectClipRejected("anim_unsorted_bone.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone id=\"typeV_Spine\">"
        "    <key time=\"0.60\" qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "    <key time=\"0.00\" qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "  </bone>"
        "</animation>",
        "времена кости не возрастают");
}

TEST_F(AnimationFixture, DuplicateBoneTimesAreRejected)
{
    expectClipRejected("anim_duplicate_bone.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone id=\"typeV_Spine\">"
        "    <key time=\"0.50\" qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "    <key time=\"0.50\" qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "  </bone>"
        "</animation>",
        "времена кости не возрастают");
}

TEST_F(AnimationFixture, UnsortedRootTimesAreRejected)
{
    expectClipRejected("anim_unsorted_root.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <root>"
        "    <key time=\"1.00\" tx=\"0\" ty=\"0\" tz=\"0\"/>"
        "    <key time=\"0.00\" tx=\"0\" ty=\"0\" tz=\"0\"/>"
        "  </root>"
        "</animation>",
        "времена корня не возрастают");
}

TEST_F(AnimationFixture, EmptyClipIsRejected)
{
    expectClipRejected("anim_empty.xml",
        "<animation version=\"1\" fps=\"30\"></animation>",
        "пустой клип");
}

TEST_F(AnimationFixture, WrongVersionIsRejected)
{
    expectClipRejected("anim_version2.xml",
        "<animation version=\"2\" fps=\"30\">"
        "  <root><key time=\"0.00\" tx=\"0\" ty=\"0\" tz=\"0\"/></root>"
        "</animation>",
        "неподдерживаемая версия");
}

TEST_F(AnimationFixture, MissingVersionIsRejected)
{
    expectClipRejected("anim_no_version.xml",
        "<animation fps=\"30\">"
        "  <root><key time=\"0.00\" tx=\"0\" ty=\"0\" tz=\"0\"/></root>"
        "</animation>",
        "неподдерживаемая версия");
}

TEST_F(AnimationFixture, BoneWithoutKeysIsRejected)
{
    expectClipRejected("anim_bone_no_keys.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone id=\"typeV_Spine\"/>"
        "</animation>",
        "пустой трек кости");
}

TEST_F(AnimationFixture, BoneWithoutIdIsRejected)
{
    expectClipRejected("anim_bone_no_id.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone>"
        "    <key time=\"0.00\" qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "  </bone>"
        "</animation>",
        "<bone> без id");
}

TEST_F(AnimationFixture, BoneKeyWithoutQuaternionIsRejected)
{
    expectClipRejected("anim_key_no_quat.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone id=\"typeV_Spine\">"
        "    <key time=\"0.00\"/>"
        "  </bone>"
        "</animation>",
        "ключ кости без qx/qy/qz/qw");
}

TEST_F(AnimationFixture, BoneKeyWithoutTimeIsRejected)
{
    expectClipRejected("anim_key_no_time.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone id=\"typeV_Spine\">"
        "    <key qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "  </bone>"
        "</animation>",
        "ключ кости без time");
}

TEST_F(AnimationFixture, NonNumericTimeIsRejected)
{
    expectClipRejected("anim_key_bad_time.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <bone id=\"typeV_Spine\">"
        "    <key time=\"abc\" qx=\"0\" qy=\"0\" qz=\"0\" qw=\"1\"/>"
        "  </bone>"
        "</animation>",
        "ключ кости без time");
}

TEST_F(AnimationFixture, RootKeyWithoutTranslationIsRejected)
{
    expectClipRejected("anim_root_no_trans.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <root><key time=\"0.00\"/></root>"
        "</animation>",
        "ключ корня без tx/ty/tz");
}

TEST_F(AnimationFixture, RootKeyWithoutTimeIsRejected)
{
    expectClipRejected("anim_root_no_time.xml",
        "<animation version=\"1\" fps=\"30\">"
        "  <root><key tx=\"0\" ty=\"0\" tz=\"0\"/></root>"
        "</animation>",
        "ключ корня без time");
}

TEST_F(AnimationFixture, MissingAnimationRootIsRejected)
{
    expectClipRejected("anim_no_root.xml",
        "<something/>\n",
        "нет корня <animation>");
}

TEST(ScanAnimationDirectory, ListsXmlFilesSorted)
{
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "3dscene_anim_scan";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "nested.xml");   // каталог — не файл
    {
        std::ofstream(std::filesystem::path(dir) / "b_clip.xml") << "<animation/>";
        std::ofstream(std::filesystem::path(dir) / "a_clip.xml") << "<animation/>";
        std::ofstream(std::filesystem::path(dir) / "notes.txt") << "текст";
    }

    std::vector<std::string> files = {"sentinel"};
    std::string error;
    ASSERT_TRUE(scanAnimationDirectory(dir.string(), files, error)) << error;

    ASSERT_EQ(files.size(), 2u);
    EXPECT_NE(files[0].find("a_clip.xml"), std::string::npos);
    EXPECT_NE(files[1].find("b_clip.xml"), std::string::npos);
    EXPECT_LT(files[0], files[1]);   // сортировка по имени

    std::filesystem::remove_all(dir);
}

TEST(ScanAnimationDirectory, MissingDirectoryReportsErrorAndKeepsFiles)
{
    std::vector<std::string> files = {"sentinel"};
    std::string error;
    EXPECT_FALSE(scanAnimationDirectory("no/such/directory/3dscene", files, error));
    EXPECT_FALSE(error.empty());
    // При ошибке files не меняется (§ 4.2).
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files[0], "sentinel");
}