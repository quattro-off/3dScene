#pragma once

// Модель состояния сцены — Scene File в памяти (Classes § 9; Engine_Logic § 3, § 5.4,
// § 7, § 8). Один механизм для baseline, сохранения, загрузки и Stop: описание
// экземпляра — его конфигурация и динамическое состояние вместе; постоянные
// параметры и динамика разделены по полям (Engine_Logic § 7.2). Указатели не
// сериализуются: ссылки — устойчивые ObjectID и пути к ресурсам.

#include <expected>
#include <string>
#include <vector>

#include "Components.h"
#include "wosTypes.h"

namespace wos
{
    class WorldObject;

    // Character (Classes § 5): конфигурация — maxHealth, deathPolicy, способ
    // управления, ссылки на модель и скелет, связи с плагинами; динамика — здоровье,
    // Alive/Dead, состояние контроллера и время анимации.
    struct CharacterState
    {
        double maxHealth = 100.0;
        double health = 100.0;                        // динамика
        LifeState life = LifeState::Alive;            // динамика
        DeathPolicy deathPolicy = DeathPolicy::Remain;
        ControllerKind controllerKind = ControllerKind::None;
        ControllerState controller;                   // динамика: азимут игрока, время сценария
        std::string model;
        std::string skeleton;
        AnimationBindingComponent animation;          // время и флаги — динамика
        RagdollBindingComponent ragdoll;              // active — динамика

        bool operator==(const CharacterState&) const = default;
    };

    // PhysicalAsset (Classes § 6.1): параметры тела и коллизия — конфигурация;
    // скорости и текущая прочность — динамика.
    struct PhysicalAssetState
    {
        PhysicsComponent physics;
        CollisionShape collision;
        DurabilityComponent durability;

        bool operator==(const PhysicalAssetState&) const = default;
    };

    // StaticAsset (Classes § 6.3): шкалы прочности нет.
    struct StaticAssetState
    {
        bool collidable = true;
        std::vector<CollisionShape> collisions;

        bool operator==(const StaticAssetState&) const = default;
    };

    // StructuralAsset (Classes § 6.4): единый объект; несколько фигур — части его
    // коллизионной модели, а не отдельные объекты World. Шкалы прочности нет.
    struct StructuralAssetState
    {
        std::vector<CollisionShape> collisions;

        bool operator==(const StructuralAssetState&) const = default;
    };

    // Описание одного объекта: общая часть и состояние его категории; состояния
    // остальных категорий не используются. id недействителен — World выдаст новый.
    struct ObjectState
    {
        ObjectCategory category = ObjectCategory::Character;
        ObjectID id = ObjectID::invalid();
        std::string name;                             // имя экземпляра
        std::string resource;                         // Character Asset или Environment Asset
        Transform transform;                          // динамика
        CharacterState character;
        PhysicalAssetState physical;
        StaticAssetState staticAsset;
        StructuralAssetState structural;

        bool operator==(const ObjectState&) const = default;
    };

    // Снимок мира: глобальные параметры и объекты в порядке создания.
    struct SceneState
    {
        double floorHeight = 0.0;                     // м, высота пола (y); по умолчанию 0 (Classes § 10)
        std::vector<ObjectState> objects;

        bool operator==(const SceneState&) const = default;
    };

    // Снимок объекта (SceneState.cpp).
    ObjectState captureObject(const WorldObject& object);

    // Полная перезапись состояния объекта того же типа (restore). false-результат —
    // категория не совпадает или состояние некорректно; объект не меняется.
    std::expected<void, Error> applyObjectState(WorldObject& object, const ObjectState& state);
} // namespace wos
