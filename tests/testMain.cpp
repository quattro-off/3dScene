#include "testUtils.h"

#include <gtest/gtest.h>

#include <ed/string.h>

// Путь к скелету передаётся в аргументе; по умолчанию он ищется рядом с
// исполняемым файлом, как и у приложения. Значение читается тестами через
// test::skeletonPath().
namespace test
{
    ed::string& skeletonPath()
    {
        static ed::string value = "../animations/skeleton.xml";
        return value;
    }
}

int main(int argc, char** argv)
{
    // Аргументы, не относящиеся к gtest (путь к скелету), забираются до
    // InitGoogleTest.
    if (argc > 1) test::skeletonPath() = argv[1];

    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
