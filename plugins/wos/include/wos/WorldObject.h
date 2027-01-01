#pragma once

// Объект мира (Classes § 4.2) и его категории: Character (§ 5), PhysicalAsset,
// StaticAsset, StructuralAsset (§ 6). Каждый объект имеет устойчивый ObjectID, имя
// экземпляра, категорию, ссылку на ресурс, Transform, компоненты и состояние
// жизненного цикла. Компоненты — конкретные члены классов: ТЗ не предписывает ECS
// (Classes § 3), набор компонентов задаётся категорией и конфигурацией.
//
// Объекты создаёт ObjectFactory по описанию ObjectState, регистрирует World.
// Asset не имеет AI-контроллера и не принимает поведенческих решений (Classes § 2.3).

#include <memory>
#include <string>

#include "Components.h"
#include "Controller.h"
#include "SceneState.h"
#include "wosTypes.h"

namespace wos
{
    class ObjectFactory;
    class World;

    class WorldObject
    {
    public:
        virtual ~WorldObject() = default;
        WorldObject(const WorldObject&) = delete;
        WorldObject& operator=(const WorldObject&) = delete;

        ObjectID id() const { return id_; }
        const std::string& name() const { return name_; }
        ObjectCategory category() const { return category_; }
        const char* typeName() const { return toString(category_); }
        const std::string& resource() const { return resource_; }

        TransformComponent& transform() { return transform_; }
        const TransformComponent& transform() const { return transform_; }

        LifecycleState lifecycleState() const { return lifecycleState_; }
        bool isPendingRemoval() const { return lifecycleState_ == LifecycleState::PendingRemoval; }

        // Снимок состояния объекта (SceneState.h); перезапись — ObjectFactory::apply().
        ObjectState capture() const;

    protected:
        // Идентификатор и состояние жизненного цикла назначают реестр и World;
        // поля объекта перезаписывает ObjectFactory::apply().
        friend class ObjectRegistry;
        friend class ObjectFactory;
        friend class ObjectLifecycle;
        friend class World;

        WorldObject(ObjectCategory category, std::string name, std::string resource);

        // Заполняет часть снимка своей категории (SceneState.cpp).
        virtual void captureTo(ObjectState& out) const = 0;

        ObjectID id_ = ObjectID::invalid();
        ObjectCategory category_;
        std::string name_;
        std::string resource_;
        TransformComponent transform_;
        LifecycleState lifecycleState_ = LifecycleState::Active;
    };

    // Подвижный объект с визуальным представлением, состоянием и механизмом
    // управления (Classes § 5). Источник управления и состояние жизни независимы:
    // Dead-персонаж контроллер не обновляется.
    class Character final : public WorldObject
    {
    public:
        HealthComponent health;
        BehaviourComponent behaviour;
        ModelComponent model;
        SkeletonComponent skeleton;
        AnimationBindingComponent animation;
        RagdollBindingComponent ragdoll;
        DeathPolicy deathPolicy = DeathPolicy::Remain;

        bool isAlive() const { return health.alive(); }

        // Источник управления (Classes § 5.1). Заменяется без пересоздания Character;
        // nullptr — персонаж без контроллера (стоит).
        IController& controller() { return *controller_; }
        const IController& controller() const { return *controller_; }
        void setController(std::unique_ptr<IController> controller);

    protected:
        friend class ObjectFactory;
        Character(std::string name, std::string resource);
        void captureTo(ObjectState& out) const override;

    private:
        std::unique_ptr<IController> controller_ = std::make_unique<IdleController>();
    };

    // Цельный физический объект (Classes § 6.1): Transform, модель, коллизионная
    // форма, физические параметры и шкала прочности. Разрушение на фрагменты
    // не предусмотрено.
    class PhysicalAsset final : public WorldObject
    {
    public:
        PhysicsComponent physics;
        CollisionShape collision;
        DurabilityComponent durability;

    protected:
        friend class ObjectFactory;
        PhysicalAsset(std::string name, std::string resource);
        void captureTo(ObjectState& out) const override;
    };

    // Неподвижный объект окружения (Classes § 6.3): решатель его не перемещает,
    // в столкновениях участвует, когда collidable. Шкалы прочности нет.
    class StaticAsset final : public WorldObject
    {
    public:
        bool collidable = true;
        CollisionComponent collisions;

    protected:
        friend class ObjectFactory;
        StaticAsset(std::string name, std::string resource);
        void captureTo(ObjectState& out) const override;
    };

    // Крупный объект, имитирующий строение (Classes § 6.4): один ObjectID, один
    // Transform, один ресурс; несколько фигур — его коллизионная модель.
    class StructuralAsset final : public WorldObject
    {
    public:
        CollisionComponent collisions;

    protected:
        friend class ObjectFactory;
        StructuralAsset(std::string name, std::string resource);
        void captureTo(ObjectState& out) const override;
    };

    // Категория типа объекта — для перечисления ObjectRegistry::enumerate<T>().
    template <typename T> struct CategoryOf;
    template <> struct CategoryOf<Character> { static constexpr ObjectCategory value = ObjectCategory::Character; };
    template <> struct CategoryOf<PhysicalAsset> { static constexpr ObjectCategory value = ObjectCategory::PhysicalAsset; };
    template <> struct CategoryOf<StaticAsset> { static constexpr ObjectCategory value = ObjectCategory::StaticAsset; };
    template <> struct CategoryOf<StructuralAsset> { static constexpr ObjectCategory value = ObjectCategory::StructuralAsset; };
} // namespace wos
