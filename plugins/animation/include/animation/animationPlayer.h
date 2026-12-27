#pragma once

// Проигрывание клипа: время, скорость, зацикливание и вычисление поз
// (спецификация Animation v1.0 § 4.3; GUI v1.0 § 11.5). Плеер не пишет
// в скелет — это делает AnimationSource (§ 4.4).
//
// Шаблон подсистемы анимации (спецификация § 2.4): наполнение плагина не
// определено. Работают транспорт (клип, время, скорость, зацикливание) и
// выдача bind-позы скелета; поза по трекам клипа --- TODO.
//
// База корня (rootBase_) и bind-ориентации захватываются при построении:
// хост перезаписывает world_root_position и ориентации костей (запись позы
// Ragdoll), поэтому живое чтение skeleton_.world_root_position не годится.

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "animationTypes.h"

namespace skel { class Skeleton; class Bone; }

namespace anim
{
    // Мировая поза кости на момент времени: положение сустава, мировая
    // ориентация и локальная ориентация относительно родителя.
    struct BonePose
    {
        osg::Vec3d position;          // мировой
        osg::Quatd worldOrientation;  // мировая
        osg::Quatd localOrientation;  // относительно родителя
    };

    class AnimationPlayer
    {
    public:
        // skeleton должен жить дольше плеера (инвалидируется Skeleton::load(),
        // как SkeletonAdapter).
        explicit AnimationPlayer(const skel::Skeleton& skeleton);

        // nullptr — снять клип: время 0, playing false. При смене клипа
        // время и проигрывание сбрасываются.
        void setClip(const AnimationClip* clip);
        const AnimationClip* clip() const { return clip_; }

        void play();                          // playing = true
        void pause();                         // playing = false
        void stop();                          // pause + time = 0
        void seek(double time);               // зажим в [0, duration]
        void setSpeed(double speed);          // > 0; по умолчанию 1.0
        void setLoop(bool loop);              // по умолчанию false

        // Сдвигает время на speed * deltaTime: при loop — по кругу, иначе
        // зажим на duration (playing сохраняется). Без клипа не меняет время.
        void tick(double deltaTime);

        double time() const { return time_; }
        double duration() const { return clip_ != nullptr ? clip_->duration : 0.0; }
        bool playing() const { return playing_; }

        // Поза костей в порядке Skeleton::bones: прямая кинематика по bind-ориентациям,
        // корень --- в rootBase_. out очищается и дополняется boneCount() записями.
        // TODO(анимация): поза на момент time по трекам клипа.
        void evaluate(double time, std::vector<BonePose>& out) const;

        // Индекс корневой кости в Skeleton::bones (для записи позиции корня).
        size_t rootBoneIndex() const { return rootIndex_; }

    private:
        // Рекурсивная прямая кинематика: позиции и ориентации потомков кости index.
        void evaluateBone(const skel::Bone& bone, size_t index, std::vector<BonePose>& out) const;

        const skel::Skeleton& skeleton_;
        const AnimationClip* clip_ = nullptr;
        double time_ = 0.0;
        double speed_ = 1.0;
        bool playing_ = false;
        bool loop_ = false;

        // Захвачено при построении.
        osg::Vec3d rootBase_{};
        size_t rootIndex_ = 0;
        std::unordered_map<std::string, size_t> boneIndexById_;
        std::vector<osg::Quatd> bindOrientations_;
    };
} // namespace anim
