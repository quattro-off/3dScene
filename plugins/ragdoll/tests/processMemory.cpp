// Память процесса для нагрузочных тестов (спецификация § 21.4): рабочий набор.
// Отдельный файл, чтобы заголовки Windows не пересекались с остальными включаемыми
// файлами проекта.

#include <cstddef>

#if defined(_WIN32)
#define NOMINMAX
#include <Windows.h>
#include <Psapi.h>
#if defined(_MSC_VER)
#pragma comment(lib, "psapi.lib")
#endif

size_t workingSetBytes()
{
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return 0;
    return size_t(counters.WorkingSetSize);
}

#else

size_t workingSetBytes()
{
    return 0;
}

#endif
