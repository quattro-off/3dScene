#pragma once

// SkeletonAdapter — единственная точка взаимодействия Ragdoll с существующим
// Skeleton (спецификация § 8). Адаптер создаётся для одного skel::Skeleton
// сразу после его загрузки, не владеет им и живёт столько же, сколько скелет:
// повторный Skeleton::load() делает прежние указатели на кости недействительными.
//
// Адаптер работает с костями скелета (их индексами в Skeleton::bones) и, после
// привязки профиля (setProfile), — с телами профиля (§ 10.4): поза и скорости
// тел строятся по соответствию костей SkeletonMapping.
//
// Ragdoll Core не меняет дерево Bone и поля length: запись позы — только через
// Bone::set_orientation() управляющих и корневой костей и поле
// Skeleton::world_root_position.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "ragdollTypes.h"

namespace skel
{
    class Skeleton;
}

namespace ragdoll
{
    struct RagdollProfile;

    class SkeletonAdapter
    {
    public:
        virtual ~SkeletonAdapter() = default;

        // Скелет, к которому привязан адаптер.
        virtual const skel::Skeleton& skeleton() const = 0;

        // --- Доступ к костям (профиль не нужен) -----------------------------------
        // Индекс кости — её индекс в Skeleton::bones.

        // Число костей скелета.
        virtual size_t boneCount() const = 0;

        // Мировое преобразование кости в текущей позе: положение — её сустав,
        // ориентация — мировая ориентация. false — индекс вне диапазона.
        virtual bool boneTransform(uint32_t boneIndex, BodyTransform& transform) const = 0;

        // То же в bind pose — позе скелета в момент создания адаптера (§ 8.1).
        virtual bool bindBoneTransform(uint32_t boneIndex, BodyTransform& transform) const = 0;

        // Индекс кости по её идентификатору; SkeletonMapping::noBone — кости нет.
        virtual uint32_t boneIndex(const char* id) const = 0;

        // --- Тела профиля ----------------------------------------------------------
        // Связывает адаптер с телами профиля: строит SkeletonMapping (§ 9), после чего
        // readPose(), readMotion() и writePose() работают с телами профиля. Адаптер
        // сохраняет собственную копию профиля — изменения профиля вызывающей стороны
        // после привязки на него не влияют.
        // false — профиль не соответствует скелету, текст — в error; привязка не меняется.
        virtual bool setProfile(const RagdollProfile& profile, std::string& error) = 0;

        // Мировые преобразования тел (§ 10.4) в текущей позе: положение — сустав
        // управляющей кости, ориентация — рамка тела. Пусто, пока профиль не привязан.
        virtual SkeletonPose readPose() const = 0;

        // Источник позы вызывает после каждого изменения позы скелета.
        // time — монотонное время источника, секунды. Хранятся два последних отсчёта;
        // отсчёт с временем не больше предыдущего игнорируется.
        virtual void samplePose(double time) = 0;

        // Скорости тел по двум последним отсчётам (§ 10.2): линейные — центров масс,
        // угловые — мировые. false — профиля нет, отсчётов меньше двух или интервал
        // между ними нулевой; motion не меняется.
        virtual bool readMotion(SkeletonMotion& motion) const = 0;

        // Записывает позу тел в Skeleton (§ 10.3, § 10.5). Число преобразований должно
        // совпадать с числом тел профиля, иначе запись не выполняется.
        virtual void writePose(const SkeletonPose& pose) = 0;

        // Сбрасывает собственный кэш адаптера — отсчёты позы. Мировые преобразования
        // костей адаптер перевычисляет при каждом чтении, поэтому другой кэш не нужен.
        virtual void invalidatePoseCache() = 0;
    };

    // Адаптер над прямой кинематикой проекта (skel::ChainFk) для загруженного скелета.
    std::unique_ptr<SkeletonAdapter> createSkeletonAdapter(skel::Skeleton& skeleton);
} // namespace ragdoll
