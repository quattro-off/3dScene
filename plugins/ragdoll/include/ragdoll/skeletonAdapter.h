#pragma once

// SkeletonAdapter — единственная точка взаимодействия Ragdoll с существующим
// Skeleton (спецификация § 8). Адаптер создаётся для одного skel::Skeleton
// сразу после его загрузки, не владеет им и живёт столько же, сколько скелет:
// повторный Skeleton::load() делает прежние указатели на кости недействительными.
//
// Ragdoll Core не меняет дерево Bone и поля length: запись позы — только через
// Bone::set_orientation() управляющих и корневой костей и поле
// Skeleton::world_root_position.

#include <memory>

#include "ragdollTypes.h"

namespace skel
{
    class Skeleton;
}

namespace ragdoll
{
    class SkeletonAdapter
    {
    public:
        virtual ~SkeletonAdapter() = default;

        // Скелет, к которому привязан адаптер.
        virtual const skel::Skeleton& skeleton() const = 0;

        // Мировые преобразования тел (§ 10.4) в текущей позе.
        virtual SkeletonPose readPose() const = 0;

        // Источник позы вызывает после каждого изменения позы скелета.
        // time — монотонное время источника, секунды. Хранятся два последних отсчёта.
        virtual void samplePose(double time) = 0;

        // Скорости тел по двум последним отсчётам (§ 10.2).
        // false — отсчётов меньше двух или интервал между ними нулевой; motion не меняется.
        virtual bool readMotion(SkeletonMotion& motion) const = 0;

        // Записывает позу в Skeleton (§ 10.3, § 10.5).
        virtual void writePose(const SkeletonPose& pose) = 0;

        // Сбрасывает собственный кэш адаптера (отсчёты позы и экземпляр ChainFk).
        virtual void invalidatePoseCache() = 0;
    };

    // Адаптер над прямой кинематикой проекта (skel::ChainFk) для загруженного скелета.
    std::unique_ptr<SkeletonAdapter> createSkeletonAdapter(skel::Skeleton& skeleton);
} // namespace ragdoll
