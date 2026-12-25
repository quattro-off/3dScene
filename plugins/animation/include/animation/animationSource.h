#pragma once

// Источник позы сцены (спецификация Animation v1.0 § 4.4; спецификация
// Ragdoll v1.2 § 16): владеет плеером, записывает позы в Skeleton и
// отдаёт отсчёты адаптеру для readMotion().
//
// Время жизни: skeleton и adapter живут дольше источника и инвалидируются
// Skeleton::load(); хост пересоздаёт источник при перезагрузке скелета
// (GUI v1.0 § 11.3.2).

#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "animationPlayer.h"

namespace ragdoll { class SkeletonAdapter; }
namespace skel { class Skeleton; }

namespace anim
{
    class AnimationSource
    {
    public:
        AnimationSource(skel::Skeleton& skeleton, ragdoll::SkeletonAdapter& adapter);

        AnimationSource(const AnimationSource&) = delete;
        AnimationSource& operator=(const AnimationSource&) = delete;

        AnimationPlayer& player() { return player_; }
        const AnimationPlayer& player() const { return player_; }

        // Кадр приложения (фаза панели GUI, до физического шага — GUI § 11.7):
        // tick плеера, запись поз и samplePose. false — плеер не играет:
        // скелет не трогает.
        bool update(double deltaTime);

        // Принудительное применение позы на момент time (scrub, стоп):
        // seek, запись поз и samplePose.
        void applyAt(double time);

        // Bind-поза скелета: локальные ориентации и позиция корня,
        // захваченные при создании источника; плеер останавливается.
        void resetToBind();

        const std::vector<osg::Quatd>& bindOrientations() const { return bindOrientations_; }
        const osg::Vec3d& bindRootPosition() const { return bindRoot_; }

    private:
        // Запись поз в скелет: Bone::set_orientation по всем костям и
        // world_root_position корня; затем adapter_.samplePose(clock_).
        void writePoses(const std::vector<BonePose>& poses);

        skel::Skeleton& skeleton_;
        ragdoll::SkeletonAdapter& adapter_;
        AnimationPlayer player_;

        std::vector<osg::Quatd> bindOrientations_;  // по порядку Skeleton::bones
        osg::Vec3d bindRoot_{};
        size_t rootIndex_ = 0;
        double clock_ = 0.0;                        // монотонное время источника, с
    };
} // namespace anim