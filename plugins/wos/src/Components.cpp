#include "wos/Components.h"

#include <osg/mathCompat.h>

#include <string>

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
    }

    // --- HealthComponent ---------------------------------------------------------

    bool HealthComponent::applyDamage(double amount)
    {
        if (!alive() || !(amount > 0.0))
            return false;

        currentHealth -= amount;
        if (currentHealth <= 0.0)
        {
            currentHealth = 0.0;
            state = LifeState::Dead;
            return true;
        }
        return false;
    }

    bool HealthComponent::validate(std::string* reason) const
    {
        if (!(maxHealth > 0.0))
            return fail(reason, "maxHealth: конечное значение больше нуля");
        if (!(currentHealth >= 0.0) || !(currentHealth <= maxHealth))
            return fail(reason, "currentHealth: значение в диапазоне [0, maxHealth]");
        const LifeState expected = currentHealth > 0.0 ? LifeState::Alive : LifeState::Dead;
        if (state != expected)
            return fail(reason, "state: Dead тогда и только тогда, когда здоровье равно нулю");
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    // --- DurabilityComponent -----------------------------------------------------

    bool DurabilityComponent::applyDamage(double amount)
    {
        if (exhausted() || !(amount > 0.0))
            return false;

        currentDurability -= amount;
        if (currentDurability <= 0.0)
        {
            currentDurability = 0.0;
            return true;
        }
        return false;
    }

    bool DurabilityComponent::validate(std::string* reason) const
    {
        if (!(maxDurability > 0.0))
            return fail(reason, "maxDurability: конечное значение больше нуля");
        if (!(currentDurability >= 0.0) || !(currentDurability <= maxDurability))
            return fail(reason, "currentDurability: значение в диапазоне [0, maxDurability]");
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    // --- PhysicsComponent --------------------------------------------------------

    bool PhysicsComponent::validate(std::string* reason) const
    {
        if (!(mass > 0.0))
            return fail(reason, "mass: конечное значение больше нуля");
        if (!(friction >= 0.0))
            return fail(reason, "friction: конечное значение не меньше нуля");
        if (!(restitution >= 0.0) || !(restitution <= 1.0))
            return fail(reason, "restitution: значение в диапазоне [0, 1]");
        if (!(linearDamping >= 0.0) || !(angularDamping >= 0.0))
            return fail(reason, "damping: конечные значения не меньше нуля");
        if (!osg::isFinite(linearVelocity) || !osg::isFinite(angularVelocity))
            return fail(reason, "velocity: нечисловое значение");
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    // --- CollisionShape ----------------------------------------------------------

    CollisionShape CollisionShape::box(const osg::Vec3d& halfExtents, const osg::Vec3d& offset)
    {
        CollisionShape shape;
        shape.type = CollisionShapeType::Box;
        shape.halfExtents = halfExtents;
        shape.offset = offset;
        return shape;
    }

    CollisionShape CollisionShape::sphere(double radius, const osg::Vec3d& offset)
    {
        CollisionShape shape;
        shape.type = CollisionShapeType::Sphere;
        shape.radius = radius;
        shape.offset = offset;
        return shape;
    }

    CollisionShape CollisionShape::capsule(double halfHeight, double radius, const osg::Vec3d& offset)
    {
        CollisionShape shape;
        shape.type = CollisionShapeType::Capsule;
        shape.halfHeight = halfHeight;
        shape.radius = radius;
        shape.offset = offset;
        return shape;
    }

    bool CollisionShape::validate(std::string* reason) const
    {
        if (!osg::isFinite(offset))
            return fail(reason, "collision offset: нечисловое значение");
        if (!osg::isValid(rotation))
            return fail(reason, "collision rotation: нулевой или нечисловой кватернион");

        switch (type)
        {
        case CollisionShapeType::Box:
            if (!(halfExtents.x > 0.0) || !(halfExtents.y > 0.0) || !(halfExtents.z > 0.0))
                return fail(reason, "collision box: каждый полуразмер конечен и больше нуля");
            break;
        case CollisionShapeType::Sphere:
            if (!(radius > 0.0))
                return fail(reason, "collision sphere: радиус конечен и больше нуля");
            break;
        case CollisionShapeType::Capsule:
            if (!(radius > 0.0))
                return fail(reason, "collision capsule: радиус конечен и больше нуля");
            if (!(halfHeight >= 0.0))
                return fail(reason, "collision capsule: половина длины конечна и не меньше нуля");
            break;
        }
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    bool CollisionComponent::validate(std::string* reason) const
    {
        for (size_t index = 0; index < shapes.size(); ++index)
        {
            std::string text;
            if (!shapes[index].validate(&text))
                return fail(reason, "collision[" + std::to_string(index) + "]: " + text);
        }
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    // --- Связи с плагинами ---------------------------------------------------------

    bool AnimationBindingComponent::validate(std::string* reason) const
    {
        if (!(time >= 0.0))
            return fail(reason, "animation time: конечное значение не меньше нуля");
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    bool RagdollBindingComponent::validate(std::string* reason) const
    {
        if (active && profile.empty())
            return fail(reason, "ragdoll: активной связи нужен профиль");
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    bool validatePoseSources(const AnimationBindingComponent& animation,
                             const RagdollBindingComponent& ragdoll, std::string* reason)
    {
        if (animation.active && ragdoll.active)
            return fail(reason, "pose sources: Animation и Ragdoll не могут писать позу скелета одновременно");
        if (reason != nullptr)
            reason->clear();
        return true;
    }
} // namespace wos
