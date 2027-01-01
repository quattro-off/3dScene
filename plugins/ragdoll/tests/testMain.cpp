#include "testUtils.h"

#include <gtest/gtest.h>

namespace test
{
    ed::string& skeletonPath()
    {
        static ed::string value = "../animations/skeleton.xml";
        return value;
    }

    ed::string& profilePath()
    {
        static ed::string value = "../plugins/ragdoll/profiles/typeV_human.xml";
        return value;
    }
}

int main(int argc, char** argv)
{
    // Аргументы, не относящиеся к gtest (пути к скелету и к профилю), забираются
    // до InitGoogleTest.
    if (argc > 1) test::skeletonPath() = argv[1];
    if (argc > 2) test::profilePath() = argv[2];

    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
