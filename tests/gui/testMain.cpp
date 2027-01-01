#include "testGuiUtils.h"

#include <gtest/gtest.h>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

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
#ifdef _MSC_VER
    // Ассерт CRT (в него уходит и IM_ASSERT ImGui) — в stderr с завершением:
    // иначе при регрессии всплывает модальный диалог и подвешивает прогон.
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif

    // Аргументы, не относящиеся к gtest (пути к скелету и к профилю),
    // забираются до InitGoogleTest.
    if (argc > 1) test::skeletonPath() = argv[1];
    if (argc > 2) test::profilePath() = argv[2];

    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}