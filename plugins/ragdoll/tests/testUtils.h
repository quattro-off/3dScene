#pragma once

// Общие помощники тестов плагина Ragdoll.

#include <ed/string.h>

namespace test
{
    // Путь к skeleton.xml: задаётся в main() из argv[1]; по умолчанию файл
    // ищется рядом с исполняемым файлом, как у приложения.
    ed::string& skeletonPath();
}
