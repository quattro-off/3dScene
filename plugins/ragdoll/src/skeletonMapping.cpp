#include "ragdoll/skeletonMapping.h"

#include "ragdoll/ragdollProfile.h"

#include "skeleton.h"

#include <string>
#include <utility>
#include <vector>

namespace ragdoll
{
    namespace
    {
        constexpr uint32_t noBone = SkeletonMapping::noBone;
        constexpr size_t npos = SkeletonMapping::npos;

        // Индекс кости по идентификатору; noBone --- кости нет.
        uint32_t findBone(const skel::Skeleton& skeleton, const std::string& id)
        {
            const auto found = skeleton.bone_names.find(ed::string(id.c_str()));
            if (found == skeleton.bone_names.end() || found->second >= skeleton.bones.size())
                return noBone;
            return static_cast<uint32_t>(found->second);
        }

        // Родитель кости в дереве скелета по её цепочке к корню; noBone --- корень
        // или цепочка повреждена.
        uint32_t parentBone(const skel::Skeleton& skeleton, uint32_t bone)
        {
            if (bone == noBone || bone >= skeleton.chains.size()) return noBone;
            const ed::vector<uint32_t>& chain = skeleton.chains[bone];
            if (chain.size() < 2 || chain[0] != bone) return noBone;
            return chain[1] < skeleton.bones.size() ? static_cast<uint32_t>(chain[1]) : noBone;
        }

        bool fail(std::string& error, const std::string& message)
        {
            error = "SkeletonMapping::build: " + message;
            return false;
        }
    }

    bool SkeletonMapping::build(const skel::Skeleton& skeleton, const RagdollProfile& profile,
                                SkeletonMapping& mapping, std::string& error)
    {
        SkeletonMapping built;
        const size_t bodyCount = profile.bodies.size();
        const size_t boneCount = skeleton.bones.size();

        if (bodyCount == 0) return fail(error, "the profile has no bodies");
        if (bodyCount > 255) return fail(error, "the profile has more than 255 bodies");
        if (boneCount == 0) return fail(error, "the skeleton has no bones");

        // Управляющие кости и дистальные суставы.
        built.drivers_.assign(bodyCount, noBone);
        built.tips_.assign(bodyCount, noBone);
        for (size_t body = 0; body < bodyCount; ++body)
        {
            const BodySettings& settings = profile.bodies[body];
            if (settings.id.empty()) return fail(error, "body " + std::to_string(body) + " has no id");
            if (profile.bodyIndex(settings.id) != body)
                return fail(error, "body id '" + settings.id + "' is not unique");
            if (settings.driver.empty())
                return fail(error, "body '" + settings.id + "' has no driver bone");

            built.drivers_[body] = findBone(skeleton, settings.driver);
            if (built.drivers_[body] == noBone)
                return fail(error, "body '" + settings.id + "': driver bone '" + settings.driver +
                                   "' is not in the skeleton");
            built.tips_[body] = findBone(skeleton, settings.tip);
            if (built.tips_[body] == noBone)
                return fail(error, "body '" + settings.id + "': tip bone '" + settings.tip +
                                   "' is not in the skeleton");
        }
        for (size_t a = 0; a < bodyCount; ++a)
            for (size_t b = a + 1; b < bodyCount; ++b)
                if (built.drivers_[a] == built.drivers_[b])
                    return fail(error, "bodies '" + profile.bodies[a].id + "' and '" +
                                       profile.bodies[b].id + "' have the same driver bone '" +
                                       profile.bodies[a].driver + "'");

        // Кость -> тело, которым она управляет.
        built.bodyOfDriver_.assign(boneCount, npos);
        for (size_t body = 0; body < bodyCount; ++body) built.bodyOfDriver_[built.drivers_[body]] = body;

        // Тело ближайшей управляющей кости на пути от кости к корню (включая саму кость).
        const auto bodyAbove = [&](uint32_t bone, size_t& body) -> bool
        {
            for (size_t step = 0; bone != noBone && step <= boneCount; ++step)
            {
                if (built.bodyOfDriver_[bone] != npos)
                {
                    body = built.bodyOfDriver_[bone];
                    return true;
                }
                bone = parentBone(skeleton, bone);
            }
            return false;
        };

        // Соединения: дерево тел.
        if (profile.joints.size() != bodyCount - 1)
            return fail(error, "the profile has " + std::to_string(bodyCount) + " bodies and " +
                               std::to_string(profile.joints.size()) + " joints; a tree needs " +
                               std::to_string(bodyCount - 1) + " joints");
        std::vector<size_t> parentBody(bodyCount, npos);
        for (size_t joint = 0; joint < profile.joints.size(); ++joint)
        {
            const JointSettings& settings = profile.joints[joint];
            const size_t parent = profile.bodyIndex(settings.parent);
            const size_t child = profile.bodyIndex(settings.child);
            if (parent == npos || child == npos)
                return fail(error, "joint " + std::to_string(joint) + ": parent '" + settings.parent +
                                   "' or child '" + settings.child + "' is not a body id");
            if (parent == child)
                return fail(error, "joint " + std::to_string(joint) + ": parent and child are the same body");
            if (parentBody[child] != npos)
                return fail(error, "body '" + settings.child + "' is a child of more than one joint");
            parentBody[child] = parent;
        }

        size_t roots = 0;
        for (size_t body = 0; body < bodyCount; ++body)
        {
            if (parentBody[body] != npos) continue;
            built.rootBody_ = body;
            ++roots;
        }
        if (roots != 1)
            return fail(error, "the joints do not form a tree: " + std::to_string(roots) +
                               " bodies have no parent joint");

        // Каждое тело достижимо из корня; родитель по соединению --- тело, внутри
        // которого лежит управляющая кость дочернего.
        for (size_t body = 0; body < bodyCount; ++body)
        {
            size_t current = body;
            for (size_t depth = 0; current != built.rootBody_ && depth <= bodyCount; ++depth)
                current = parentBody[current];
            if (current != built.rootBody_)
                return fail(error, "body '" + profile.bodies[body].id + "' is not connected to '" +
                                   profile.bodies[built.rootBody_].id + "'");
            if (body == built.rootBody_) continue;

            size_t owner = npos;
            if (!bodyAbove(parentBone(skeleton, built.drivers_[body]), owner) || owner != parentBody[body])
                return fail(error, "body '" + profile.bodies[body].id + "' must follow '" +
                                   profile.bodies[parentBody[body]].id + "' in the bone tree: bone '" +
                                   profile.bodies[body].driver + "' does not descend from '" +
                                   profile.bodies[parentBody[body]].driver + "'");
        }

        // Выше управляющей кости корневого тела других управляющих костей нет.
        size_t above = npos;
        if (bodyAbove(parentBone(skeleton, built.drivers_[built.rootBody_]), above))
            return fail(error, "body '" + profile.bodies[above].id + "' lies above the root body '" +
                               profile.bodies[built.rootBody_].id + "' in the bone tree");

        // Дистальный сустав --- внутри сегмента либо сустав дочернего тела.
        for (size_t body = 0; body < bodyCount; ++body)
        {
            const uint32_t tip = built.tips_[body];
            size_t owner = npos;
            if (tip == built.drivers_[body] || !bodyAbove(tip, owner))
                return fail(error, "body '" + profile.bodies[body].id + "': tip bone '" +
                                   profile.bodies[body].tip + "' is not in its segment");
            const size_t tipBody = built.bodyOfDriver_[tip];
            const bool isChildJoint = tipBody != npos && parentBody[tipBody] == body;
            if (owner != body && !isChildJoint)
                return fail(error, "body '" + profile.bodies[body].id + "': tip bone '" +
                                   profile.bodies[body].tip + "' belongs to body '" +
                                   profile.bodies[owner].id + "'");
        }

        // Жёстко привязанные кости: каждая кость входит ровно в одно тело; кости выше
        // управляющей кости корневого тела относятся к корневому телу.
        built.attached_.assign(bodyCount, {});
        for (uint32_t bone = 0; bone < boneCount; ++bone)
        {
            size_t owner = npos;
            if (!bodyAbove(bone, owner)) owner = built.rootBody_;
            if (built.bodyOfDriver_[bone] == npos) built.attached_[owner].push_back(bone);
        }

        mapping = std::move(built);
        return true;
    }

    bool SkeletonMapping::isValid() const
    {
        return !drivers_.empty() && rootBody_ != npos;
    }

    size_t SkeletonMapping::bodyCount() const
    {
        return drivers_.size();
    }

    size_t SkeletonMapping::rootBody() const
    {
        return rootBody_;
    }

    uint32_t SkeletonMapping::driverBone(RagdollBodyId body) const
    {
        return body < drivers_.size() ? drivers_[body] : noBone;
    }

    uint32_t SkeletonMapping::tipBone(RagdollBodyId body) const
    {
        return body < tips_.size() ? tips_[body] : noBone;
    }

    const std::vector<uint32_t>& SkeletonMapping::attachedBones(RagdollBodyId body) const
    {
        static const std::vector<uint32_t> none;
        return body < attached_.size() ? attached_[body] : none;
    }

    bool SkeletonMapping::isDriverBone(uint32_t boneIndex) const
    {
        return bodyOfDriver(boneIndex) != npos;
    }

    size_t SkeletonMapping::bodyOfDriver(uint32_t boneIndex) const
    {
        return boneIndex < bodyOfDriver_.size() ? bodyOfDriver_[boneIndex] : npos;
    }
} // namespace ragdoll
