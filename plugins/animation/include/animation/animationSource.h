#pragma once

// Источник позы сцены (спецификация Animation v1.0 § 4.4; спецификация
// Ragdoll v1.2 § 16): владеет плеером и хранит bind-позу скелета.
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено. Работают захват bind-позы и возврат в неё (resetToBind) ---
// это часть загрузки скелета; запись поз клипов в Skeleton и отсчёты
// адаптера для readMotion() --- TODO.
//
// Время жизни: skeleton и adapter живут дольше источника и инвалидируются
// Skeleton::load(); хост пересоздаёт источник при перезагрузке скелета
// (GUI v1.0 § 11.3.2).

#include <cstddef>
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

        // Кадр приложения: в шаблоне ничего не делает. false --- поза не изменена.
        // TODO(анимация): tick плеера, запись поз и samplePose адаптера.
        bool update(double deltaTime);

        // Принудительное применение позы на момент time (прокрутка, стоп): в шаблоне
        // ничего не делает. TODO(анимация): поза клипа на момент time.
        void applyAt(double time);

        // Bind-поза скелета: локальные ориентации и позиция корня,
        // захваченные при создании источника; плеер останавливается, отсчёты
        // адаптера сбрасываются (скачок позы не попадает в скорости).
        void resetToBind();

        const std::vector<osg::Quatd>& bindOrientations() const { return bindOrientations_; }
        const osg::Vec3d& bindRootPosition() const { return bindRoot_; }

    private:
        skel::Skeleton& skeleton_;
        ragdoll::SkeletonAdapter& adapter_;
        AnimationPlayer player_;

        std::vector<osg::Quatd> bindOrientations_;  // по порядку Skeleton::bones
        osg::Vec3d bindRoot_{};
    };
} // namespace anim
