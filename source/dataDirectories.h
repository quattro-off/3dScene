#pragma once

// Каталоги данных приложения относительно каталога над исполняемым файлом
// (для build/scene3d.exe и build/scene3d_editor.exe --- корень репозитория).
// Профили Ragdoll остаются в plugins/ragdoll/profiles/ (source/ragdollPanel.cpp);
// данные анимации --- в animations/; файлы сцен WOS --- в scenes/.
//
// dataDirectory() --- код приложения с SDL3 (исполняемые файлы); панели берут
// каталог аргументом конструктора и сами SDL не вызывают.

#include <SDL3/SDL.h>

#include <filesystem>
#include <string>

namespace app
{
    // Каталог данных анимации: skeleton.xml, клипы *.anim, бленд-спейсы *.lua
    // (спецификация Animation v1.0 § 2). Отсюда вкладка Animation берёт список
    // файлов скелета до первой загрузки.
    constexpr const char* kAnimationsDirectory = "animations";

    // Каталог файлов сцен WOS (*.xml, формат Scene File) редактора scene3d_editor.
    constexpr const char* kScenesDirectory = "scenes";

    // Каталог данных приложения --- над каталогом исполняемого файла: в нём
    // animations/ и plugins/ragdoll/profiles/. SDL_GetBasePath() возвращает
    // путь с конечным разделителем и владеет им сам. Пустая строка --- SDL не
    // дала путь; панели тогда ищут данные относительно рабочего каталога.
    inline std::string dataDirectory()
    {
        const char* base = SDL_GetBasePath();
        if (base == nullptr)
            return std::string();
        const std::filesystem::path executableDirectory(base);
        return executableDirectory.parent_path().parent_path().string();
    }
}
