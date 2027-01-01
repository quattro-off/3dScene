#include "wos/wosTypes.h"

#include <string>
#include <utility>

namespace wos
{
    namespace
    {
        // Поиск имени в таблице из count строк; found — индекс значения.
        bool findName(const char* const* names, size_t count, const std::string& text, size_t& found)
        {
            for (size_t index = 0; index < count; ++index)
            {
                if (text == names[index])
                {
                    found = index;
                    return true;
                }
            }
            return false;
        }
    }

    std::string Error::text() const
    {
        std::string result = "[";
        result += toString(code);
        result += "] ";
        result += message;
        if (object.isValid())
            result += " — объект " + std::to_string(object.value);
        if (!resource.empty())
            result += " — " + resource;
        return result;
    }

    const char* toString(SceneMode value)
    {
        switch (value)
        {
        case SceneMode::Edit: return "Edit";
        case SceneMode::Simulation: return "Simulation";
        case SceneMode::Pause: return "Pause";
        }
        return "Edit";
    }

    const char* toString(ObjectCategory value)
    {
        switch (value)
        {
        case ObjectCategory::Character: return "Character";
        case ObjectCategory::PhysicalAsset: return "PhysicalAsset";
        case ObjectCategory::StaticAsset: return "StaticAsset";
        case ObjectCategory::StructuralAsset: return "StructuralAsset";
        }
        return "Character";
    }

    const char* toString(LifecycleState value)
    {
        return value == LifecycleState::Active ? "Active" : "PendingRemoval";
    }

    const char* toString(LifeState value)
    {
        return value == LifeState::Alive ? "Alive" : "Dead";
    }

    const char* toString(DeathPolicy value)
    {
        switch (value)
        {
        case DeathPolicy::Remain: return "Remain";
        case DeathPolicy::Remove: return "Remove";
        case DeathPolicy::Ragdoll: return "Ragdoll";
        case DeathPolicy::Animation: return "Animation";
        }
        return "Remain";
    }

    const char* toString(DamageType value)
    {
        switch (value)
        {
        case DamageType::Generic: return "Generic";
        case DamageType::Kinetic: return "Kinetic";
        case DamageType::Explosive: return "Explosive";
        case DamageType::Environmental: return "Environmental";
        }
        return "Generic";
    }

    const char* toString(Gait value)
    {
        switch (value)
        {
        case Gait::Slow: return "Slow";
        case Gait::Walk: return "Walk";
        case Gait::Run: return "Run";
        case Gait::Sprint: return "Sprint";
        }
        return "Walk";
    }

    const char* toString(Posture value)
    {
        switch (value)
        {
        case Posture::Stand: return "Stand";
        case Posture::Crouch: return "Crouch";
        case Posture::Prone: return "Prone";
        }
        return "Stand";
    }

    const char* toString(ControllerKind value)
    {
        switch (value)
        {
        case ControllerKind::None: return "None";
        case ControllerKind::Player: return "Player";
        case ControllerKind::AI: return "AI";
        case ControllerKind::Script: return "Script";
        case ControllerKind::Hybrid: return "Hybrid";
        }
        return "None";
    }

    const char* toString(CollisionShapeType value)
    {
        switch (value)
        {
        case CollisionShapeType::Box: return "Box";
        case CollisionShapeType::Sphere: return "Sphere";
        case CollisionShapeType::Capsule: return "Capsule";
        }
        return "Box";
    }

    const char* toString(ErrorCode value)
    {
        switch (value)
        {
        case ErrorCode::InvalidArgument: return "InvalidArgument";
        case ErrorCode::NotFound: return "NotFound";
        case ErrorCode::WrongMode: return "WrongMode";
        case ErrorCode::IoFailure: return "IoFailure";
        case ErrorCode::BadFormat: return "BadFormat";
        case ErrorCode::Internal: return "Internal";
        }
        return "Internal";
    }

    bool parseSceneMode(const std::string& text, SceneMode& out)
    {
        static const char* const names[] = {"Edit", "Simulation", "Pause"};
        size_t found = 0;
        if (!findName(names, 3, text, found))
            return false;
        out = static_cast<SceneMode>(found);
        return true;
    }

    bool parseObjectCategory(const std::string& text, ObjectCategory& out)
    {
        static const char* const names[] = {"Character", "PhysicalAsset", "StaticAsset", "StructuralAsset"};
        size_t found = 0;
        if (!findName(names, 4, text, found))
            return false;
        out = static_cast<ObjectCategory>(found);
        return true;
    }

    bool parseLifeState(const std::string& text, LifeState& out)
    {
        if (text == "Alive")
            out = LifeState::Alive;
        else if (text == "Dead")
            out = LifeState::Dead;
        else
            return false;
        return true;
    }

    bool parseDeathPolicy(const std::string& text, DeathPolicy& out)
    {
        static const char* const names[] = {"Remain", "Remove", "Ragdoll", "Animation"};
        size_t found = 0;
        if (!findName(names, 4, text, found))
            return false;
        out = static_cast<DeathPolicy>(found);
        return true;
    }

    bool parseDamageType(const std::string& text, DamageType& out)
    {
        static const char* const names[] = {"Generic", "Kinetic", "Explosive", "Environmental"};
        size_t found = 0;
        if (!findName(names, 4, text, found))
            return false;
        out = static_cast<DamageType>(found);
        return true;
    }

    bool parseGait(const std::string& text, Gait& out)
    {
        static const char* const names[] = {"Slow", "Walk", "Run", "Sprint"};
        size_t found = 0;
        if (!findName(names, 4, text, found))
            return false;
        out = static_cast<Gait>(found);
        return true;
    }

    bool parsePosture(const std::string& text, Posture& out)
    {
        static const char* const names[] = {"Stand", "Crouch", "Prone"};
        size_t found = 0;
        if (!findName(names, 3, text, found))
            return false;
        out = static_cast<Posture>(found);
        return true;
    }

    bool parseControllerKind(const std::string& text, ControllerKind& out)
    {
        static const char* const names[] = {"None", "Player", "AI", "Script", "Hybrid"};
        size_t found = 0;
        if (!findName(names, 5, text, found))
            return false;
        out = static_cast<ControllerKind>(found);
        return true;
    }

    bool parseCollisionShapeType(const std::string& text, CollisionShapeType& out)
    {
        static const char* const names[] = {"Box", "Sphere", "Capsule"};
        size_t found = 0;
        if (!findName(names, 3, text, found))
            return false;
        out = static_cast<CollisionShapeType>(found);
        return true;
    }
} // namespace wos
