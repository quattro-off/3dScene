#pragma once

// Scene File (Classes § 9; Engine_Logic § 3, § 7): состав сцены, экземпляры, ObjectID,
// Transform, параметры экземпляров, ссылки на ресурсы и динамическое состояние — в XML
// (tinyxml2, как skeleton.xml и профили Ragdoll). Содержимое ресурсов файл не
// дублирует. Постоянная конфигурация и динамическое состояние разнесены по элементам:
// <character>/<physical>/<static>/<structural> — конфигурация, <controller>/<motion> —
// динамика, которая нужна для продолжения после Save в Pause (Engine_Logic § 7.2).
//
// Единицы — как в Classes § 10: метры, килограммы, секунды, рад/с. Указатели не
// сериализуются.

#include <expected>
#include <string>

#include "SceneState.h"
#include "wosTypes.h"

namespace wos
{
    // Версия формата. Файл другой версии не загружается (Engine_Logic § 3, п. 1).
    constexpr int kSceneFormatVersion = 1;

    // Читает Scene File: версия, глобальные параметры (floor_height), объекты.
    // Ошибка — файл не прочитан, формат чужой или данные некорректны; текст —
    // с именем файла и строкой XML.
    std::expected<SceneState, Error> loadSceneFile(const std::string& path);

    // То же из текста XML; origin — имя источника для сообщений.
    std::expected<SceneState, Error> parseSceneState(const std::string& xml, const std::string& origin = {});

    // Сериализует состояние в текст XML.
    std::expected<std::string, Error> serializeSceneState(const SceneState& state);

    // Сохраняет атомарно (Engine_Logic § 7.3): запись во временный файл → проверка
    // (файл читается обратно и даёт то же состояние) → замена целевого файла.
    // При ошибке прежний файл не повреждён.
    std::expected<void, Error> saveSceneFile(const std::string& path, const SceneState& state);
} // namespace wos
