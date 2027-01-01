#pragma once

// Каталоги данных приложения относительно каталога над исполняемым файлом
// (для build/scene3d.exe --- корень репозитория). Профили Ragdoll остаются в
// plugins/ragdoll/profiles/ (source/ragdollPanel.cpp); данные анимации ---
// в animations/.

namespace app
{
    // Каталог данных анимации: skeleton.xml, клипы *.anim, бленд-спейсы *.lua
    // (спецификация Animation v1.0 § 2). Отсюда вкладка Animation берёт список
    // файлов скелета до первой загрузки.
    constexpr const char* kAnimationsDirectory = "animations";
}
