#pragma once

// SkeletonMapping — соответствие костей скелета и физических тел Ragdoll
// (спецификация § 9). Соответствия задаёт профиль, а не код: для каждого тела —
// управляющая кость (driver) и дистальный сустав (tip). Остальные кости тела —
// жёстко привязанные: их локальные преобразования остаются из bind pose, и Ragdoll
// их не меняет.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ragdollTypes.h"

namespace skel
{
    class Skeleton;
}

namespace ragdoll
{
    struct RagdollProfile;

    class SkeletonMapping
    {
    public:
        // Кость с таким индексом в скелете отсутствует.
        static constexpr uint32_t noBone = 0xFFFFFFFFu;
        // Тела с таким индексом в профиле нет.
        static constexpr size_t npos = static_cast<size_t>(-1);

        // Строит соответствие для скелета и проверяет его (§ 9.2): все кости
        // профиля найдены в скелете, каждая ровно один раз.
        // false — профиль не соответствует скелету, текст — в error; mapping не меняется.
        static bool build(const skel::Skeleton& skeleton, const RagdollProfile& profile,
                          SkeletonMapping& mapping, std::string& error);

        bool isValid() const;

        // Число тел — как в профиле.
        size_t bodyCount() const;

        // Индексы костей в Skeleton::bones; noBone — тело вне профиля.
        uint32_t driverBone(RagdollBodyId body) const;       // управляющая кость тела
        uint32_t tipBone(RagdollBodyId body) const;          // дистальный сустав тела
        const std::vector<uint32_t>& attachedBones(RagdollBodyId body) const;   // жёстко привязанные

        // Кость с индексом boneIndex в Skeleton::bones — управляющая.
        bool isDriverBone(uint32_t boneIndex) const;

        // Тело, которым управляет кость boneIndex; npos — кость не управляющая.
        size_t bodyOfDriver(uint32_t boneIndex) const;

    private:
        std::vector<uint32_t> drivers_;                      // по индексу тела
        std::vector<uint32_t> tips_;                         // по индексу тела
        std::vector<std::vector<uint32_t>> attached_;        // по индексу тела
    };
} // namespace ragdoll
