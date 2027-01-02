#include "testUtils.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace
{
    using skel::Skeleton;

    bool empty(const skel::Skeleton& skel)
    {
        return skel.bones.empty() && skel.chains.empty() && skel.bone_names.empty() &&
               skel.skeleton.get_child().empty();
    }

    // Путь к skeleton.json: тот же каталог, что и у skeleton.xml (test::skeletonPath()).
    std::string skeletonJson()
    {
        const std::string xml(test::skeletonPath().c_str());
        return (fs::path(xml).parent_path() / "skeleton.json").string();
    }
}

// skeleton.json загружается публичным загрузчиком (дубль loadSkeletonFile):
// та же структура, что и у skeleton.xml — 75 суставов, согласованные индексы,
// цепочки и иерархия.
TEST(LoaderJson, Structure)
{
    Skeleton skel;
    std::string error;
    ASSERT_TRUE(skel::loadSkeletonJsonFile(skeletonJson().c_str(), skel, error)) << error;

    EXPECT_EQ(skel.bones.size(), 75u);
    EXPECT_EQ(skel.chains.size(), 75u);
    EXPECT_EQ(skel.bone_names.size(), 75u);

    bool consistent = true;
    for (size_t i = 0; consistent && i < skel.bones.size(); ++i)
    {
        const skel::Bone* bone = skel.bones[i];
        consistent = bone != nullptr && skel.bone_names.at(bone->get_id()) == i &&
                     skel.chains[i].front() == i;
    }

    for (size_t i = 0; consistent && i < skel.bones.size(); ++i)
    {
        const auto& chain = skel.chains[i];
        consistent = consistent && !chain.empty() && chain.back() == 0;

        for (size_t j = 1; consistent && j < chain.size(); ++j)
        {
            bool child = false;
            for (const skel::Bone& candidate : skel.bones[chain[j]]->get_child())
                child = child || &candidate == skel.bones[chain[j - 1]];
            consistent = consistent && child;
        }
    }

    EXPECT_TRUE(consistent);
    EXPECT_TRUE(skel.skeleton.get_id() == "RootNode");
}

// skeleton.json — конвертация skeleton.xml: загрузчик JSON и загрузчик XML
// дают один скелет (тот же порядок и id костей, те же длины, ориентации и
// мировые позиции суставов).
TEST(LoaderJson, MatchesXml)
{
    Skeleton fromXml;
    Skeleton fromJson;
    ASSERT_TRUE(fromXml.load(test::skeletonPath()));
    ASSERT_TRUE(fromJson.loadJson(skeletonJson()));

    ASSERT_EQ(fromXml.bones.size(), fromJson.bones.size());
    ASSERT_EQ(fromXml.bone_names.size(), fromJson.bone_names.size());

    for (size_t i = 0; i < fromXml.bones.size(); ++i)
    {
        EXPECT_EQ(fromXml.bones[i]->get_id(), fromJson.bones[i]->get_id());
        EXPECT_PRED_FORMAT3(test::VecNear, fromXml.bones[i]->get_length(),
                            fromJson.bones[i]->get_length(), 1e-12);
        EXPECT_TRUE(test::sameRotation(fromXml.bones[i]->get_orientation(),
                                       fromJson.bones[i]->get_orientation()));
    }

    for (const char* id : {"typeV_Pelvis", "typeV_L_Hand", "typeV_R_Hand",
                           "typeV_L_Foot", "typeV_Head"})
    {
        const ed::string boneId(id);
        ASSERT_TRUE(fromXml.bone_names.count(boneId) != 0);
        EXPECT_PRED_FORMAT3(test::VecNear,
                            test::jointPosition(fromXml, boneId),
                            test::jointPosition(fromJson, boneId), 1e-9);
    }
}

// Некорректные JSON-файлы отклоняются; скелет остаётся пустым, и после
// ошибок корректный файл загружается.
TEST(LoaderJson, MalformedFiles)
{
    Skeleton skel;
    const fs::path dir = fs::temp_directory_path() / "scene3d_tests_loader_json";
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir, ignored);

    const auto write = [&dir](const char* name, const std::string& text)
    {
        const fs::path path = dir / name;
        std::ofstream out(path, std::ios::binary);
        out << text;
        return path;
    };

    EXPECT_FALSE(skel.loadJson((dir / "missing.json").string()));
    EXPECT_TRUE(empty(skel));

    for (const auto& [name, text] :
         std::initializer_list<std::pair<const char*, std::string>>{
             {"empty.json", ""},
             {"garbage.json", "{not json"},
             {"no_collada.json", "{}"},
             {"no_scene.json", "{\"COLLADA\":{}"},
             {"no_node.json",
              "{\"COLLADA\":{\"library_visual_scenes\":{\"visual_scene\":{}}}}"},
             {"short_matrix.json",
              "{\"COLLADA\":{\"library_visual_scenes\":{\"visual_scene\":"
              "{\"node\":{\"id\":\"R\",\"type\":\"JOINT\",\"node\":[],\"matrix\":"
              "[1,0,0,0,0,1,0,0,0,0,1,0]}}}}"},
         })
    {
        SCOPED_TRACE(name);
        EXPECT_FALSE(skel.loadJson(write(name, text).string()));
        EXPECT_TRUE(empty(skel));
    }

    EXPECT_TRUE(skel.loadJson(skeletonJson()));
    EXPECT_EQ(skel.bones.size(), 75u);

    fs::remove_all(dir, ignored);
}