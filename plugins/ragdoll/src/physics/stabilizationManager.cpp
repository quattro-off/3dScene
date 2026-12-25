#include "joltPhysicsBackend.h"

#include <algorithm>
#include <cmath>

namespace ragdoll
{
    // Сравнения записаны как «не меньше порога», чтобы нечисловая скорость или
    // координата не прошла проверку покоя.

    bool StabilizationManager::isQuiet(const StabilizationSettings& settings,
                                       const SkeletonMotion& velocities)
    {
        for (const osg::Vec3d& linear : velocities.linear)
            if (!(linear.length() < settings.linearSpeedThreshold)) return false;
        for (const osg::Vec3d& angular : velocities.angular)
            if (!(angular.length() < settings.angularSpeedThreshold)) return false;
        return true;
    }

    bool StabilizationManager::isMotionless(const StabilizationSettings& settings,
                                            const SkeletonPose& before, const SkeletonPose& now)
    {
        if (before.empty() || before.size() != now.size()) return false;

        for (size_t i = 0; i < now.size(); ++i)
        {
            if (!((now[i].position - before[i].position).length() < settings.positionDeltaThreshold))
                return false;

            // Угол между ориентациями: 2 * arccos(|q_before * q_now|).
            const osg::Quatd& a = before[i].orientation;
            const osg::Quatd& b = now[i].orientation;
            const double dot = std::abs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
            const double angle = 2.0 * std::acos(std::min(1.0, dot));
            if (!(angle < settings.rotationDeltaThreshold)) return false;
        }
        return true;
    }

    bool StabilizationManager::isResting(const StabilizationSettings& settings,
                                         const SkeletonPose& before, const SkeletonPose& now,
                                         const SkeletonMotion& velocities)
    {
        return isQuiet(settings, velocities) && isMotionless(settings, before, now);
    }

    bool StabilizationManager::isForced(const StabilizationSettings& settings, double activeTime,
                                        const std::vector<osg::Vec3d>& centersOfMass)
    {
        if (activeTime > settings.maxActiveTime) return true;
        for (const osg::Vec3d& center : centersOfMass)
            if (center[1] < settings.killHeight) return true;
        return false;
    }
} // namespace ragdoll
