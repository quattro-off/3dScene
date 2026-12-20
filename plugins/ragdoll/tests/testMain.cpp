#include "testUtils.h"

#include <gtest/gtest.h>

namespace test
{
    ed::string& skeletonPath()
    {
        static ed::string value = "../skeleton.xml";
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
