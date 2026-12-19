#include "testUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <ed/string.h>
#include <ed/vector.h>

namespace fs = std::filesystem;

namespace
{
    using skel::Skeleton;
    using osg::Vec3d;
    using osg::Quatd;

    const char* const kUpper = "typeV_L_UpperArm";
    const char* const kHand = "typeV_L_Hand";

    // Файлы скелетов во временном каталоге (при создании – некорректные);
    // удаляются при выходе.
    class BadSkeletons
    {
    public:
        explicit BadSkeletons(const fs::path& skeleton)
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            dir_ = fs::temp_directory_path() / ("scene3d_tests_" + std::to_string(stamp));
            fs::create_directories(dir_);

            write("empty.xml", "");
            write("garbage.xml", "<COLLADA><library_visual_scenes>");
            write("no_scene.xml", "<COLLADA/>");
            write("no_node.xml",
                  "<COLLADA><library_visual_scenes><visual_scene/></library_visual_scenes></COLLADA>");
            writeShortMatrix(skeleton);
        }

        ~BadSkeletons()
        {
            std::error_code error;
            if (!dir_.empty()) fs::remove_all(dir_, error);
        }

        BadSkeletons(const BadSkeletons&) = delete;
        BadSkeletons& operator=(const BadSkeletons&) = delete;

    fs::path path(const char* name) const { return dir_ / name; }

    // Записывает в каталог ещё один файл и возвращает его путь.
    fs::path write(const char* name, const ed::string& text) const
    {
        std::ofstream out(dir_ / name, std::ios::binary);
        out << text;
        return dir_ / name;
    }

private:
    fs::path dir_;

        // Настоящий скелет, в первой матрице которого 12 чисел вместо 16.
        void writeShortMatrix(const fs::path& skeleton) const
        {
            std::ifstream input(skeleton, std::ios::binary);
            std::ostringstream buffer;
            buffer << input.rdbuf();
            ed::string text = buffer.str();

            const ed::string open = "<matrix sid=\"matrix\">";
            const size_t start = text.find(open);
            const size_t stop = text.find("</matrix>", start);

            if (start != ed::string::npos && stop != ed::string::npos)
            {
                text = text.substr(0, start) + open + "1 0 0 0.002476 0 1 0 0 0" +
                       text.substr(stop);
            }

            write("short_matrix.xml", text);
        }
    };

    bool empty(const skel::Skeleton& skel)
    {
        return skel.bones.empty() && skel.chains.empty() && skel.bone_names.empty() &&
               skel.skeleton.get_child().empty();
    }
} // namespace

TEST(Loader, Structure)
{
    Skeleton skel;
    ASSERT_TRUE(skel.load(test::skeletonPath()));

    // 75 суставов (RootNode над typeV); индексы, цепочки и иерархия
    // согласованы между собой.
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

    // Цепочка — путь к корню: каждый предыдущий сустав является
    // ребёнком следующего.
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

    const size_t upperIndex = skel.bone_names.at(kUpper);
    EXPECT_TRUE(skel.skeleton.get_id() == "RootNode" &&
                skel.skeleton.getBoneById(kUpper) == skel.bones[upperIndex]);
}

TEST(Loader, MissingAndMalformedFiles)
{
    Skeleton skel;
    BadSkeletons bad(test::skeletonPath().c_str());

    EXPECT_FALSE(skel.load(bad.path("missing.xml").string()));
    EXPECT_TRUE(empty(skel));

    for (const char* name : {"empty.xml", "garbage.xml", "no_scene.xml",
                             "no_node.xml", "short_matrix.xml"})
    {
        SCOPED_TRACE(name);
        EXPECT_FALSE(skel.load(bad.path(name).string()));
        EXPECT_TRUE(empty(skel));
    }

    // Корректный файл загружается после ошибок.
    EXPECT_TRUE(skel.load(test::skeletonPath()));
    EXPECT_EQ(skel.bones.size(), 75u);
}

TEST(Loader, Reload)
{
    Skeleton skel;
    BadSkeletons bad(test::skeletonPath().c_str());

    ASSERT_TRUE(skel.load(test::skeletonPath()));
    const Vec3d bind = test::jointPosition(skel, kHand);

    // Поза изменена: плечо повёрнуто, кисть сместилась.
    const ed::string upper(kUpper);
    skel.skeleton.getBoneById(upper)->set_orientation(
        test::rot('x', test::kPi / 2) * skel.skeleton.getBoneById(upper)->get_orientation());
    EXPECT_GT((test::jointPosition(skel, kHand) - bind).length(), 0.1);

    // Повторная загрузка заменяет скелет: поза файла.
    EXPECT_TRUE(skel.load(test::skeletonPath()));
    EXPECT_EQ(skel.bones.size(), 75u);
    EXPECT_EQ(skel.chains.size(), 75u);
    EXPECT_EQ(skel.bone_names.size(), 75u);
    EXPECT_PRED_FORMAT3(test::VecNear,
                        test::jointPosition(skel, kHand), bind, 1e-12);

    // bones[] указывает на кости текущего дерева в порядке обхода в глубину.
    ed::vector<const skel::Bone*> tree;
    std::function<void(const skel::Bone&)> walk = [&](const skel::Bone& bone)
    {
        tree.push_back(&bone);
        for (const skel::Bone& child : bone.get_child()) walk(child);
    };
    walk(skel.skeleton);

    EXPECT_EQ(tree.size(), skel.bones.size());
    EXPECT_TRUE(std::equal(tree.begin(), tree.end(), skel.bones.begin()));

    // После неудачной загрузки корректный файл загружается.
    EXPECT_FALSE(skel.load(bad.path("no_scene.xml").string()));
    EXPECT_TRUE(empty(skel));
    EXPECT_TRUE(skel.load(test::skeletonPath()));
}

TEST(Loader, Orientations)
{
    Skeleton skel;
    ASSERT_TRUE(skel.load(test::skeletonPath()));

    // У листьев *Nub в файле отражение вместо поворота; ориентация всё
    // равно единичная.
    double worst = 0.0;

    for (const skel::Bone* bone : skel.bones)
        worst = std::max(worst, std::abs(bone->get_orientation().length() - 1.0));

    EXPECT_NEAR(worst, 0.0, 1e-12);
}

// Матрица узла в файле – построчно, в столбцово-векторной записи (трансляция
// в 4-м столбце); загрузчик транспонирует её. Смещение и ориентация кости –
// заданные матрицей; масштаб блока поворота в ориентацию не входит.
TEST(Loader, NodeMatrix)
{
    BadSkeletons files(test::skeletonPath().c_str());
    files.write("node_matrix.xml",
                "<COLLADA><library_visual_scenes><visual_scene>"
                "<node id=\"RootNode\">"
                "<matrix>1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1</matrix>"
                // Поворот на 90° вокруг X, смещение (0.1, 0.2, 0.3).
                "<node id=\"Turned\" type=\"JOINT\">"
                "<matrix>1 0 0 0.1 0 0 -1 0.2 0 1 0 0.3 0 0 0 1</matrix>"
                // Поворот на 90° вокруг Y, блок поворота увеличен вдвое.
                "<node id=\"Scaled\" type=\"JOINT\">"
                "<matrix>0 0 2 0.5 0 2 0 0.25 -2 0 0 0.125 0 0 0 1</matrix>"
                "</node></node></node>"
                "</visual_scene></library_visual_scenes></COLLADA>");

    Skeleton skel;
    ASSERT_TRUE(skel.load(files.path("node_matrix.xml").string()));
    ASSERT_EQ(skel.bones.size(), 3u);

    // Ось Y повернутой кости направлена вдоль +Z.
    const skel::Bone* turned = skel.bones[1];
    EXPECT_PRED_FORMAT3(test::VecNear, turned->get_length(), Vec3d(0.1, 0.2, 0.3), 1e-12);
    EXPECT_TRUE(test::sameRotation(turned->get_orientation(), Quatd(test::kPi / 2, Vec3d(1, 0, 0))));
    EXPECT_PRED_FORMAT3(test::VecNear, turned->get_orientation() * Vec3d(0, 1, 0), Vec3d(0, 0, 1), 1e-12);

    // Масштаб отброшен: ориентация – поворот на 90° вокруг Y, ось Z кости
    // направлена вдоль +X.
    const skel::Bone* scaled = skel.bones[2];
    EXPECT_PRED_FORMAT3(test::VecNear, scaled->get_length(), Vec3d(0.5, 0.25, 0.125), 1e-12);
    EXPECT_TRUE(test::sameRotation(scaled->get_orientation(), Quatd(test::kPi / 2, Vec3d(0, 1, 0))));
    EXPECT_PRED_FORMAT3(test::VecNear, scaled->get_orientation() * Vec3d(0, 0, 1), Vec3d(1, 0, 0), 1e-12);
}
