#include <gtest/gtest.h>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

int main(int argc, char** argv)
{
#ifdef _MSC_VER
    // Ассерт CRT — в stderr с завершением: иначе при регрессии всплывает
    // модальный диалог и подвешивает прогон.
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif

    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
