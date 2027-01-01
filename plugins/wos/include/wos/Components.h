#pragma once

// Компоненты объектов (Classes § 5.2, § 6.2): здоровье и прочность, физическое и
// коллизионное представления, поведение, модель и связи с плагинами. Компоненты —
// данные с проверкой допустимости; состояния мира они не меняют: HealthComponent не
// управляет физическим решателем и анимационным плеером (Classes § 5.3), а тела и
// коллизии создаёт физическая подсистема по описанию PhysicsComponent и CollisionComponent.
//
// Только osgMath и стандартная библиотека.

#include <string>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "Transform.h"
#include "wosTypes.h"

namespace wos
{
    // TransformComponent (Classes § 5.2): положение, ориентация и масштаб — сам Transform.
    using TransformComponent = Transform;

    // Здоровье и состояние Alive/Dead (Classes § 5.3). Инвариант: Dead тогда и только
    // тогда, когда здоровье равно нулю.
    struct HealthComponent
    {
        double maxHealth = 100.0;              // > 0
        double currentHealth = 100.0;          // [0, maxHealth]
        LifeState state = LifeState::Alive;

        bool alive() const { return state == LifeState::Alive; }

        // Урон amount > 0: здоровье уменьшается не ниже нуля. true — в этом вызове
        // здоровье достигло нуля и персонаж перешёл в Dead; для Dead повторный вызов
        // ничего не меняет и возвращает false (смерть формируется однократно).
        bool applyDamage(double amount);

        bool validate(std::string* reason = nullptr) const;
        bool operator==(const HealthComponent&) const = default;
    };

    // Шкала прочности PhysicalAsset (Classes § 6.2): maxDurability > 0,
    // currentDurability в [0, maxDurability]. Прочность независима от массы;
    // при нуле объект ставится в очередь удаления, фрагменты не создаются.
    struct DurabilityComponent
    {
        double maxDurability = 100.0;
        double currentDurability = 100.0;

        bool exhausted() const { return currentDurability <= 0.0; }

        // true — в этом вызове прочность достигла нуля.
        bool applyDamage(double amount);

        bool validate(std::string* reason = nullptr) const;
        bool operator==(const DurabilityComponent&) const = default;
    };

    // Физическое представление (Classes § 5.2, § 6.1): параметры тела и его
    // динамическое состояние. Прочность — отдельная шкала (DurabilityComponent).
    struct PhysicsComponent
    {
        double mass = 1.0;                     // кг, > 0
        double friction = 0.5;                 // >= 0
        double restitution = 0.0;              // [0, 1]
        double linearDamping = 0.05;
        double angularDamping = 0.05;

        // Динамическое состояние: сохраняется в Pause (Engine_Logic § 7.2).
        osg::Vec3d linearVelocity;             // м/с
        osg::Vec3d angularVelocity;            // рад/с, мировая

        bool validate(std::string* reason = nullptr) const;
        bool operator==(const PhysicsComponent&) const = default;
    };

    // Форма коллайдера: размеры и положение в осях объекта. Визуальная геометрия и
    // коллизионная независимы (Classes § 2.5).
    struct CollisionShape
    {
        CollisionShapeType type = CollisionShapeType::Box;
        osg::Vec3d halfExtents{0.5, 0.5, 0.5}; // Box: полуразмеры, м
        double radius = 0.5;                   // Sphere, Capsule: м
        double halfHeight = 0.0;               // Capsule: половина длины цилиндрической части, м
        osg::Vec3d offset;                     // м, центр фигуры в осях объекта
        osg::Quatd rotation;                   // ориентация фигуры в осях объекта; ось капсулы — локальная Y

        static CollisionShape box(const osg::Vec3d& halfExtents, const osg::Vec3d& offset = osg::Vec3d());
        static CollisionShape sphere(double radius, const osg::Vec3d& offset = osg::Vec3d());
        static CollisionShape capsule(double halfHeight, double radius,
                                      const osg::Vec3d& offset = osg::Vec3d());

        bool validate(std::string* reason = nullptr) const;
        bool operator==(const CollisionShape&) const = default;
    };

    // Коллизионное представление (Classes § 5.2, § 6.4): одна или несколько фигур.
    // Фигуры StructuralAsset — части единого объекта, а не объекты World.
    struct CollisionComponent
    {
        std::vector<CollisionShape> shapes;

        bool validate(std::string* reason = nullptr) const;
        bool operator==(const CollisionComponent&) const = default;
    };

    // Состояние поведения персонажа (Classes § 5.2): логика — в контроллере, здесь —
    // результат подшага.
    enum class BehaviourState : uint8_t
    {
        Idle,
        Moving,
        Dead
    };

    struct BehaviourComponent
    {
        BehaviourState state = BehaviourState::Idle;
        CharacterCommand command;              // последняя команда контроллера

        bool operator==(const BehaviourComponent&) const = default;
    };

    // ModelComponent и SkeletonComponent (Classes § 5.2): ссылки на визуальную модель
    // и на существующий скелет — пути к ресурсам. Пустая модель — берётся из ресурса
    // объекта; скелет нужен связям с Animation и Ragdoll.
    using ModelComponent = std::string;
    using SkeletonComponent = std::string;

    // Связь с Animation Plugin (Classes § 5.2, § 8): плагин остаётся владельцем
    // плеера и скелета, WOS хранит ссылки и сериализуемое время (Engine_Logic § 7.2).
    struct AnimationBindingComponent
    {
        std::string skeleton;                  // файл скелета; пусто — берётся из SkeletonComponent
        std::string clip;                      // имя клипа
        double time = 0.0;                     // с, позиция в клипе
        bool playing = false;
        bool active = false;                   // анимация — активный источник позы

        bool validate(std::string* reason = nullptr) const;
        bool operator==(const AnimationBindingComponent&) const = default;
    };

    // Связь с Ragdoll Plugin (Classes § 5.2, § 8): WOS вызывает его публичный
    // интерфейс, физическая реализация остаётся у плагина.
    struct RagdollBindingComponent
    {
        std::string profile;                   // файл профиля Ragdoll
        bool active = false;                   // Ragdoll — активный источник позы

        bool validate(std::string* reason = nullptr) const;
        bool operator==(const RagdollBindingComponent&) const = default;
    };

    // Проверка связей персонажа: запрещено одновременно записывать одну позу скелета
    // из Animation и Ragdoll в одном временном шаге (Engine_Logic § 5.1).
    bool validatePoseSources(const AnimationBindingComponent& animation,
                             const RagdollBindingComponent& ragdoll, std::string* reason = nullptr);
} // namespace wos
