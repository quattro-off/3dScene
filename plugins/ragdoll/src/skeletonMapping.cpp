#include "ragdoll/skeletonMapping.h"

#include "ragdoll/ragdollProfile.h"

#include "skeleton.h"

namespace ragdoll
{
    // Каркас: соответствие костей и тел не строится.

    bool SkeletonMapping::build(const skel::Skeleton& /*skeleton*/, const RagdollProfile& /*profile*/,
                                SkeletonMapping& /*mapping*/, std::string& error)
    {
        // TODO(этап 2): управляющие кости и дистальные суставы по профилю; жёстко
        // привязанные кости — потомки управляющей кости до следующей управляющей;
        // каждая кость скелета входит ровно в одно тело (§ 9.2).
        error = "SkeletonMapping::build: not implemented (stage 2)";
        return false;
    }

    bool SkeletonMapping::isValid() const
    {
        return false;
    }

    size_t SkeletonMapping::bodyCount() const
    {
        return drivers_.size();
    }

    uint32_t SkeletonMapping::driverBone(RagdollBodyId /*body*/) const
    {
        return noBone;
    }

    uint32_t SkeletonMapping::tipBone(RagdollBodyId /*body*/) const
    {
        return noBone;
    }

    const std::vector<uint32_t>& SkeletonMapping::attachedBones(RagdollBodyId /*body*/) const
    {
        static const std::vector<uint32_t> none;
        return none;    // TODO(этап 2): attached_[body].
    }

    bool SkeletonMapping::isDriverBone(uint32_t /*boneIndex*/) const
    {
        return false;
    }

    size_t SkeletonMapping::bodyOfDriver(uint32_t /*boneIndex*/) const
    {
        return npos;
    }
} // namespace ragdoll
