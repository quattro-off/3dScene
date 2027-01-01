#pragma once

// Загрузка клипов из файлов *.anim (бинарный дамп сцены Assimp, спецификация
// Animation v1.0 § 3.3) библиотекой Assimp и сканирование каталога клипов.
// Скелет нужен для проверки id костей; валидация данных — здесь.

#include <string>
#include <vector>

#include "animationTypes.h"

namespace skel { class Skeleton; }

namespace anim
{
    // Загружает клип из path. false — файл не прочитан или данные
    // некорректны, текст в error; clip не меняется. Проверки: одна анимация
    // в файле, частота тиков, времена и значения ключей; каналы с именами,
    // которых нет среди костей skeleton, пропускаются (§ 3.2).
    bool loadAnimationClip(const std::string& path, const skel::Skeleton& skeleton,
                           AnimationClip& clip, std::string& error);

    // Полные пути файлов *.anim в каталоге dir, отсортированные по имени.
    // false — каталог не открылся, текст в error; files не меняется.
    bool scanAnimationDirectory(const std::string& dir,
                                std::vector<std::string>& files,
                                std::string& error);
} // namespace anim
