#include "wos/ObjectLifecycle.h"

#include <algorithm>
#include <utility>

#include "wos/WorldObject.h"

namespace wos
{
    void ObjectLifecycle::activate(WorldObject& object)
    {
        object.lifecycleState_ = LifecycleState::Active;
    }

    void ObjectLifecycle::markPendingRemoval(WorldObject& object)
    {
        object.lifecycleState_ = LifecycleState::PendingRemoval;
    }

    void ObjectLifecycle::queueSpawn(ObjectState state)
    {
        pendingSpawns_.push_back(std::move(state));
    }

    void ObjectLifecycle::queueDestroy(ObjectID id)
    {
        if (id.isValid())
            pendingDestroys_.push_back(id);
    }

    void ObjectLifecycle::cancelPending()
    {
        pendingDestroys_.clear();
        pendingSpawns_.clear();
    }

    void ObjectLifecycle::flush(const Handlers& handlers)
    {
        // Удаления — раньше созданий: освобождают место в мире и в физике.
        std::vector<ObjectID> destroys;
        std::swap(destroys, pendingDestroys_);
        std::vector<ObjectState> spawns;
        std::swap(spawns, pendingSpawns_);

        for (const ObjectID id : destroys)
        {
            if (handlers.destroy)
                handlers.destroy(id);
        }
        for (ObjectState& state : spawns)
        {
            if (handlers.spawn)
                handlers.spawn(state);
        }
    }
} // namespace wos
