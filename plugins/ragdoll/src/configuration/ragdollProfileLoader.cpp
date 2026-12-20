#include "ragdoll/ragdollProfile.h"

namespace ragdoll
{
    size_t RagdollProfile::bodyIndex(const std::string& id) const
    {
        for (size_t i = 0; i < bodies.size(); ++i)
            if (bodies[i].id == id)
                return i;
        return npos;
    }

    // Каркас: загрузка профиля не реализована.

    bool loadRagdollProfile(const std::string& /*path*/, const SkeletonAdapter& /*skeleton*/,
                            RagdollProfile& /*profile*/, std::string& error)
    {
        // TODO(этап 3): разбор XML (tinyxml2), проверки § 11.3, рамки тел, длины
        // сегментов и оси суставов по bind pose (§ 10.4, § 10.7).
        error = "loadRagdollProfile: not implemented (stage 3)";
        return false;
    }
} // namespace ragdoll
