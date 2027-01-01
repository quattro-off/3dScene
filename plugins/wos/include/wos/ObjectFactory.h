#pragma once

// Фабрика объектов (Classes § 4.4): создаёт экземпляры по типу и конфигурации,
// проверяет обязательные ресурсы и компоненты. Некорректный объект не публикуется
// в активном World: описание проверяется целиком до создания, ошибка возвращается
// как явный результат с контекстом (Classes § 11).

#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "SceneState.h"
#include "wosTypes.h"

namespace wos
{
    class WorldObject;

    class ObjectFactory
    {
    public:
        ObjectFactory() = delete;

        // Проверяет описание объекта: общие поля (имя, ресурс, Transform) и компоненты
        // его категории. false — причина в reason.
        static bool validate(const ObjectState& state, std::string* reason = nullptr);

        // Создаёт объект по описанию в состоянии Active; идентификатор назначает World
        // при регистрации. Ошибка — описание некорректно.
        static std::expected<std::unique_ptr<WorldObject>, Error> create(const ObjectState& state);

        // Полная перезапись состояния объекта: имя, ресурс, Transform и компоненты.
        // Категория должна совпадать; при ошибке объект не меняется.
        static std::expected<void, Error> apply(WorldObject& object, const ObjectState& state);

        // Способы управления, реально доступные в проекте (Classes § 5.1) — для GUI.
        static std::vector<ControllerKind> availableControllers();

    private:
        // Применяют проверенное описание (ObjectFactory.cpp). Статические члены:
        // только фабрика получает доступ к защищённым полям объектов.
        static void applyCommon(WorldObject& object, const ObjectState& state);
        static void applyCharacter(class Character& object, const CharacterState& state);
        static void applyPhysical(class PhysicalAsset& object, const PhysicalAssetState& state);
        static void applyStatic(class StaticAsset& object, const StaticAssetState& state);
        static void applyStructural(class StructuralAsset& object, const StructuralAssetState& state);
    };
} // namespace wos
