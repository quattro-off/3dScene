#include "joltPhysicsBackend.h"

namespace ragdoll
{
    bool StabilizationManager::isResting(const StabilizationSettings&,
                                         const SkeletonPose& /*before*/,
                                         const SkeletonPose& /*now*/,
                                         const SkeletonMotion& /*velocities*/)
    {
        return false;   // TODO(этап 7): скорости всех тел ниже порогов; перемещение и
                        // поворот между before и now меньше порогов; контакты стабильны (§ 15.2).
    }

    bool StabilizationManager::isForced(const StabilizationSettings& /*settings*/,
                                        double /*activeTime*/,
                                        const SkeletonPose& /*current*/)
    {
        return false;   // TODO(этап 7): дольше maxActiveTime или ниже killHeight (§ 15.4).
    }
} // namespace ragdoll
