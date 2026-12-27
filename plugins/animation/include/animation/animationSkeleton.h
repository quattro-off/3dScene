#pragma once

// Загрузка скелета подсистемой анимации (спецификация Animation v1.0 § 2.4,
// § 4.6). Скелет, загруженный здесь, приложение показывает на сцене
// (DrawSkeleton) и передаёт плагину Ragdoll (адаптер хоста).
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено; загрузка скелета --- единственная реализованная возможность.
// Разбор файла делает ядро проекта (skel::loadSkeletonFile): скелет нужен
// плагину Ragdoll и без этой подсистемы.

#include <string>

namespace skel { class Skeleton; }

namespace anim
{
    // Загружает скелет из COLLADA-файла (skeleton.xml) в новый пустой объект
    // skeleton. false --- файл не прочитан, его структура некорректна или
    // в скелете есть нечисловые данные: текст причины в error, skeleton
    // следует отбросить.
    bool loadSkeleton(const std::string& path, skel::Skeleton& skeleton, std::string& error);
} // namespace anim
