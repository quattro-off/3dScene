#pragma once

// Загрузка клипов из XML и сканирование каталога клипов (спецификация
// Animation v1.0 § 3.3, § 4.2). Скелет нужен для проверки id костей;
// валидация дерева и времён — здесь.
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено, обе функции возвращают false с текстом «не реализовано».

#include <string>
#include <vector>

#include "animationTypes.h"

namespace skel { class Skeleton; }

namespace anim
{
    // Загружает клип из path. false — клип некорректен, текст в error;
    // clip не меняется. Проверки: версия, id костей против skeleton,
    // сортировка и уникальность времён, непустой клип.
    bool loadAnimationClip(const std::string& path, const skel::Skeleton& skeleton,
                           AnimationClip& clip, std::string& error);

    // Списки файлов *.xml в каталоге dir, отсортированные по имени.
    // false — каталог не открылся, текст в error; files не меняется.
    bool scanAnimationDirectory(const std::string& dir,
                                std::vector<std::string>& files,
                                std::string& error);
} // namespace anim
