#include "joltPhysicsBackend.h"

namespace ragdoll
{
    bool JoltWorldBuilder::setup(JPH::PhysicsSystem&, const JoltPhysicsBackend::WorldParameters&,
                                 std::string& error)
    {
        // TODO(этап 3): широкая фаза и границы мира; этап 5: слои столкновений и
        // фильтр self-collision (GroupFilterTable).
        error = "JoltWorldBuilder::setup: not implemented";
        return false;
    }
} // namespace ragdoll
