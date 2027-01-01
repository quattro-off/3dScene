#include "wos/WorldObject.h"

#include <utility>

namespace wos
{
    WorldObject::WorldObject(ObjectCategory category, std::string name, std::string resource)
        : category_(category), name_(std::move(name)), resource_(std::move(resource))
    {
    }

    ObjectState WorldObject::capture() const
    {
        ObjectState out;
        out.category = category_;
        out.id = id_;
        out.name = name_;
        out.resource = resource_;
        out.transform = transform_;
        captureTo(out);
        return out;
    }

    // --- Character ---------------------------------------------------------------

    Character::Character(std::string name, std::string resource)
        : WorldObject(ObjectCategory::Character, std::move(name), std::move(resource))
    {
    }

    void Character::setController(std::unique_ptr<IController> controller)
    {
        controller_ = controller != nullptr ? std::move(controller) : std::make_unique<IdleController>();
    }

    void Character::captureTo(ObjectState& out) const
    {
        out.character.maxHealth = health.maxHealth;
        out.character.health = health.currentHealth;
        out.character.life = health.state;
        out.character.deathPolicy = deathPolicy;
        out.character.controllerKind = controller_->kind();
        controller_->saveState(out.character.controller);
        out.character.model = model;
        out.character.skeleton = skeleton;
        out.character.animation = animation;
        out.character.ragdoll = ragdoll;
    }

    // --- Assets ------------------------------------------------------------------

    PhysicalAsset::PhysicalAsset(std::string name, std::string resource)
        : WorldObject(ObjectCategory::PhysicalAsset, std::move(name), std::move(resource))
    {
    }

    void PhysicalAsset::captureTo(ObjectState& out) const
    {
        out.physical.physics = physics;
        out.physical.collision = collision;
        out.physical.durability = durability;
    }

    StaticAsset::StaticAsset(std::string name, std::string resource)
        : WorldObject(ObjectCategory::StaticAsset, std::move(name), std::move(resource))
    {
    }

    void StaticAsset::captureTo(ObjectState& out) const
    {
        out.staticAsset.collidable = collidable;
        out.staticAsset.collisions = collisions.shapes;
    }

    StructuralAsset::StructuralAsset(std::string name, std::string resource)
        : WorldObject(ObjectCategory::StructuralAsset, std::move(name), std::move(resource))
    {
    }

    void StructuralAsset::captureTo(ObjectState& out) const
    {
        out.structural.collisions = collisions.shapes;
    }
} // namespace wos
