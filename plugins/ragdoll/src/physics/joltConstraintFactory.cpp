#include "joltPhysicsBackend.h"

namespace ragdoll
{
    bool JoltConstraintFactory::create(JPH::PhysicsSystem& /*physicsSystem*/, const RagdollProfile& /*profile*/,
                                       const std::vector<JPH::BodyID>& /*bodies*/,
                                       std::vector<JPH::Ref<JPH::Constraint>>& constraints, std::string& /*error*/)
    {
        // TODO(этап 4): SixDOF, Hinge и SwingTwist по профилю; рамки --- по
        // анатомическим осям § 10.7, углы --- в радианах.
        constraints.clear();
        return true;
    }
} // namespace ragdoll
