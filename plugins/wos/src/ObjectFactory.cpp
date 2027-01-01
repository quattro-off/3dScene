#include "wos/ObjectFactory.h"

#include <cmath>
#include <string>
#include <utility>

#include "wos/WorldObject.h"

namespace wos
{
    namespace
    {
        bool fail(std::string* reason, const std::string& text)
        {
            if (reason != nullptr)
                *reason = text;
            return false;
        }

        bool validateCommon(const ObjectState& state, std::string* reason)
        {
            if (state.name.empty())
                return fail(reason, "name: имя экземпляра не задано");
            if (state.resource.empty())
                return fail(reason, "resource: ссылка на ресурс не задана");
            std::string text;
            if (!state.transform.validate(&text))
                return fail(reason, text);
            return true;
        }

        bool validateCharacter(const CharacterState& state, std::string* reason)
        {
            HealthComponent health;
            health.maxHealth = state.maxHealth;
            health.currentHealth = state.health;
            health.state = state.life;

            std::string text;
            if (!health.validate(&text))
                return fail(reason, text);
            if (!std::isfinite(state.controller.heading) || !std::isfinite(state.controller.time)
                || !(state.controller.time >= 0.0))
                return fail(reason, "controller: состояние содержит нечисловое или отрицательное время");
            if (!state.animation.validate(&text))
                return fail(reason, text);
            if (!state.ragdoll.validate(&text))
                return fail(reason, text);
            if (!validatePoseSources(state.animation, state.ragdoll, &text))
                return fail(reason, text);
            return true;
        }

        bool validatePhysical(const PhysicalAssetState& state, std::string* reason)
        {
            std::string text;
            if (!state.physics.validate(&text))
                return fail(reason, text);
            if (!state.collision.validate(&text))
                return fail(reason, text);
            if (!state.durability.validate(&text))
                return fail(reason, text);
            return true;
        }

        bool validateStatic(const StaticAssetState& state, std::string* reason)
        {
            std::string text;
            CollisionComponent collisions;
            collisions.shapes = state.collisions;
            if (!collisions.validate(&text))
                return fail(reason, text);
            if (state.collidable && state.collisions.empty())
                return fail(reason, "collidable: статическому объекту, участвующему в столкновениях, нужна хотя бы одна фигура");
            return true;
        }

        bool validateStructural(const StructuralAssetState& state, std::string* reason)
        {
            if (state.collisions.empty())
                return fail(reason, "structural: строению нужна коллизионная модель — хотя бы одна фигура");
            std::string text;
            CollisionComponent collisions;
            collisions.shapes = state.collisions;
            if (!collisions.validate(&text))
                return fail(reason, text);
            return true;
        }
    }

    // --- Проверка --------------------------------------------------------------------------

    bool ObjectFactory::validate(const ObjectState& state, std::string* reason)
    {
        if (!validateCommon(state, reason))
            return false;

        switch (state.category)
        {
        case ObjectCategory::Character:
            return validateCharacter(state.character, reason);
        case ObjectCategory::PhysicalAsset:
            return validatePhysical(state.physical, reason);
        case ObjectCategory::StaticAsset:
            return validateStatic(state.staticAsset, reason);
        case ObjectCategory::StructuralAsset:
            return validateStructural(state.structural, reason);
        }
        return fail(reason, "category: неизвестная категория");
    }

    // --- Применение проверенного описания ---------------------------------------------------

    void ObjectFactory::applyCommon(WorldObject& object, const ObjectState& state)
    {
        object.name_ = state.name;
        object.resource_ = state.resource;
        object.transform_ = state.transform.normalized();
        object.lifecycleState_ = LifecycleState::Active;
    }

    void ObjectFactory::applyCharacter(Character& object, const CharacterState& state)
    {
        // Контроллер сохраняется, когда способ управления тот же (в нём может жить
        // состояние приложения); иначе создаётся заново.
        if (object.controller().kind() != state.controllerKind)
            object.setController(createController(state.controllerKind));
        object.controller().restoreState(state.controller);

        object.health.maxHealth = state.maxHealth;
        object.health.currentHealth = state.health;
        object.health.state = state.life;
        object.behaviour.state = state.life == LifeState::Alive ? BehaviourState::Idle : BehaviourState::Dead;
        object.behaviour.command = CharacterCommand{};
        object.deathPolicy = state.deathPolicy;
        object.model = state.model;
        object.skeleton = state.skeleton;
        object.animation = state.animation;
        object.ragdoll = state.ragdoll;
    }

    void ObjectFactory::applyPhysical(PhysicalAsset& object, const PhysicalAssetState& state)
    {
        object.physics = state.physics;
        object.collision = state.collision;
        object.durability = state.durability;
    }

    void ObjectFactory::applyStatic(StaticAsset& object, const StaticAssetState& state)
    {
        object.collidable = state.collidable;
        object.collisions.shapes = state.collisions;
    }

    void ObjectFactory::applyStructural(StructuralAsset& object, const StructuralAssetState& state)
    {
        object.collisions.shapes = state.collisions;
    }

    // --- Создание и перезапись --------------------------------------------------------------

    std::expected<std::unique_ptr<WorldObject>, Error> ObjectFactory::create(const ObjectState& state)
    {
        std::string reason;
        if (!validate(state, &reason))
            return std::unexpected(Error(ErrorCode::InvalidArgument, reason, state.id, state.resource));

        // Конструкторы защищены: объекты создаёт только фабрика (Classes § 4.4).
        std::unique_ptr<WorldObject> object;
        switch (state.category)
        {
        case ObjectCategory::Character:
        {
            auto character = std::unique_ptr<Character>(new Character(state.name, state.resource));
            applyCharacter(*character, state.character);
            object = std::move(character);
            break;
        }
        case ObjectCategory::PhysicalAsset:
        {
            auto asset = std::unique_ptr<PhysicalAsset>(new PhysicalAsset(state.name, state.resource));
            applyPhysical(*asset, state.physical);
            object = std::move(asset);
            break;
        }
        case ObjectCategory::StaticAsset:
        {
            auto asset = std::unique_ptr<StaticAsset>(new StaticAsset(state.name, state.resource));
            applyStatic(*asset, state.staticAsset);
            object = std::move(asset);
            break;
        }
        case ObjectCategory::StructuralAsset:
        {
            auto asset = std::unique_ptr<StructuralAsset>(new StructuralAsset(state.name, state.resource));
            applyStructural(*asset, state.structural);
            object = std::move(asset);
            break;
        }
        }
        applyCommon(*object, state);
        return object;
    }

    std::expected<void, Error> ObjectFactory::apply(WorldObject& object, const ObjectState& state)
    {
        if (object.category() != state.category)
            return std::unexpected(Error(ErrorCode::InvalidArgument,
                                         std::string("apply: категория не совпадает — ") + toString(state.category),
                                         object.id(), object.resource()));

        std::string reason;
        if (!validate(state, &reason))
            return std::unexpected(Error(ErrorCode::InvalidArgument, reason, object.id(), state.resource));

        // Всё проверено — объект меняется целиком.
        switch (state.category)
        {
        case ObjectCategory::Character:
            applyCharacter(static_cast<Character&>(object), state.character);
            break;
        case ObjectCategory::PhysicalAsset:
            applyPhysical(static_cast<PhysicalAsset&>(object), state.physical);
            break;
        case ObjectCategory::StaticAsset:
            applyStatic(static_cast<StaticAsset&>(object), state.staticAsset);
            break;
        case ObjectCategory::StructuralAsset:
            applyStructural(static_cast<StructuralAsset&>(object), state.structural);
            break;
        }
        applyCommon(object, state);
        return {};
    }

    std::vector<ControllerKind> ObjectFactory::availableControllers()
    {
        // AI без мозга источником не является (Classes § 13: полноценной AI-системы нет).
        return {ControllerKind::Player, ControllerKind::Script, ControllerKind::Hybrid};
    }
} // namespace wos
