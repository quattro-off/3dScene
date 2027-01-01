#include "testUtils.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace test
{
    ed::string& skeletonPath()
    {
        static ed::string value = "../animations/skeleton.xml";
        return value;
    }

    std::string& clipPath()
    {
        static std::string value = "../animations/Stand_Idle_Short.anim";
        return value;
    }

    std::string& blendPath()
    {
        static std::string value = "../animations/bs_move_simple.lua";
        return value;
    }

    bool& clipArgumentGiven()
    {
        static bool value = false;
        return value;
    }

    bool& blendArgumentGiven()
    {
        static bool value = false;
        return value;
    }
}

// Пути к скелету, тестовому клипу и бленд-спейсу передаёт CTest аргументами.
TEST(TestInputs, FilesFromArgumentsExist)
{
    // Файл, исчезнувший из каталога данных, — ошибка набора тестов, а не
    // повод тихо пропустить тесты по нему (спецификация Animation v1.0 § 6).
    if (test::clipArgumentGiven())
        EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(test::clipPath())))
            << "тестовый клип не найден: " << test::clipPath();
    if (test::blendArgumentGiven())
        EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(test::blendPath())))
            << "тестовый бленд-спейс не найден: " << test::blendPath();
}

int main(int argc, char** argv)
{
    // Аргументы, не относящиеся к gtest (пути к скелету, клипу и бленд-спейсу),
    // забираются до InitGoogleTest; параметры gtest начинаются с «--».
    std::vector<std::string> inputs;
    for (int index = 1; index < argc; ++index)
        if (std::string_view(argv[index]).substr(0, 2) != "--")
            inputs.emplace_back(argv[index]);

    if (inputs.size() > 0) test::skeletonPath() = inputs[0].c_str();
    if (inputs.size() > 1)
    {
        test::clipPath() = inputs[1];
        test::clipArgumentGiven() = true;
    }
    if (inputs.size() > 2)
    {
        test::blendPath() = inputs[2];
        test::blendArgumentGiven() = true;
    }

    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
