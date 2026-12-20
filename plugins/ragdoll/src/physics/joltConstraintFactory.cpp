#include "joltPhysicsBackend.h"

namespace ragdoll
{
    bool JoltConstraintFactory::create(JPH::PhysicsSystem&, const RagdollProfile&,
                                       const std::vector<JPH::BodyID>&,
                                       std::vector<JPH::Ref<JPH::Constraint>>& constraints)
    {
        // TODO(этап 4): SixDOF, Hinge и SwingTwist по профилю; рамки — по
        // анатомическим осям § 10.7, углы — в радианах.
        constraints.clear();
        return false;
    }
} // namespace ragdoll
