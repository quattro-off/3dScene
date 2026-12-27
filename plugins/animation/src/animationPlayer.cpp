#include "animation/animationPlayer.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "bone.h"
#include "skeleton.h"

namespace anim
{
    // Шаблон подсистемы анимации (спецификация Animation v1.0, § 2.4): плеер хранит
    // транспорт (клип, время, скорость, зацикливание) и выдаёт bind-позу скелета ---
    // прямую кинематику по ориентациям, захваченным при построении. Подстановка треков
    // клипа в позу (интерполяция ключевых кадров, трек корня) --- TODO.

    AnimationPlayer::AnimationPlayer(const skel::Skeleton& skeleton)
        : skeleton_(skeleton)
    {
        rootBase_ = skeleton_.world_root_position;

        const size_t count = skeleton_.bones.size();
        bindOrientations_.reserve(count);
        for (size_t index = 0; index < count; ++index)
        {
            skel::Bone* bone = skeleton_.bones[index];
            boneIndexById_[std::string(bone->get_id().c_str())] = index;
            bindOrientations_.push_back(bone->get_orientation());
            if (bone == &skeleton_.skeleton)
                rootIndex_ = index;
        }
    }

    void AnimationPlayer::setClip(const AnimationClip* clip)
    {
        clip_ = clip;
        time_ = 0.0;
        playing_ = false;
        // TODO(анимация): соответствие треков клипа костям скелета.
    }

    void AnimationPlayer::play()  { playing_ = true; }
    void AnimationPlayer::pause() { playing_ = false; }

    void AnimationPlayer::stop()
    {
        playing_ = false;
        time_ = 0.0;
    }

    void AnimationPlayer::seek(double time)
    {
        time_ = std::clamp(time, 0.0, duration());
    }

    void AnimationPlayer::setSpeed(double speed)
    {
        if (speed > 0.0)
            speed_ = speed;
    }

    void AnimationPlayer::setLoop(bool loop)
    {
        loop_ = loop;
    }

    void AnimationPlayer::tick(double deltaTime)
    {
        if (!playing_ || clip_ == nullptr)
            return;

        const double clipDuration = clip_->duration;
        if (!(clipDuration > 0.0))
            return;

        time_ += speed_ * deltaTime;
        if (loop_)
            time_ = std::fmod(time_, clipDuration);
        else
            time_ = std::min(time_, clipDuration);
    }

    void AnimationPlayer::evaluate(double time, std::vector<BonePose>& out) const
    {
        static_cast<void>(time);
        // TODO(анимация): поза на момент time по трекам клипа; пока --- bind-поза.
        out.clear();
        out.resize(skeleton_.bones.size());

        out[rootIndex_].position = rootBase_;
        out[rootIndex_].localOrientation = bindOrientations_[rootIndex_];
        out[rootIndex_].worldOrientation = bindOrientations_[rootIndex_];

        evaluateBone(skeleton_.skeleton, rootIndex_, out);
    }

    void AnimationPlayer::evaluateBone(const skel::Bone& bone, size_t index,
                                       std::vector<BonePose>& out) const
    {
        for (const skel::Bone& child : bone.get_child())
        {
            auto found = boneIndexById_.find(std::string(child.get_id().c_str()));
            if (found == boneIndexById_.end())
                continue;   // кость не в bones --- в FK не участвует
            const size_t childIndex = found->second;

            out[childIndex].position = out[index].position + out[index].worldOrientation * child.get_length();
            out[childIndex].localOrientation = bindOrientations_[childIndex];

            // Мировая ориентация --- локальная затем родительская: в записи
            // osgMath произведение a * b означает «сначала a, затем b»,
            // поэтому мир = local * parentWorld (как в ChainFk и адаптере).
            out[childIndex].worldOrientation =
                out[childIndex].localOrientation * out[index].worldOrientation;

            evaluateBone(child, childIndex, out);
        }
    }
} // namespace anim
