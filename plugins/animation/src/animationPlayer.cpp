#include "animation/animationPlayer.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "bone.h"
#include "skeleton.h"

namespace anim
{
    namespace
    {
        // Slerp по компонентам (в osgMath нет slerp).
        osg::Quatd SlerpQuat(const osg::Quatd& a, const osg::Quatd& b, double alpha)
        {
            double dot = a.x() * b.x() + a.y() * b.y() + a.z() * b.z() + a.w() * b.w();
            osg::Quatd bb = b;
            if (dot < 0.0)
            {
                dot = -dot;
                bb = osg::Quatd(-b.x(), -b.y(), -b.z(), -b.w());
            }

            double result[4];
            if (dot > 0.9999)
            {
                // Почти параллельны: линейная интерполяция.
                result[0] = a.x() + (bb.x() - a.x()) * alpha;
                result[1] = a.y() + (bb.y() - a.y()) * alpha;
                result[2] = a.z() + (bb.z() - a.z()) * alpha;
                result[3] = a.w() + (bb.w() - a.w()) * alpha;
            }
            else
            {
                const double theta = std::acos(dot);
                const double sinTheta = std::sin(theta);
                const double wa = std::sin((1.0 - alpha) * theta) / sinTheta;
                const double wb = std::sin(alpha * theta) / sinTheta;
                result[0] = wa * a.x() + wb * bb.x();
                result[1] = wa * a.y() + wb * bb.y();
                result[2] = wa * a.z() + wb * bb.z();
                result[3] = wa * a.w() + wb * bb.w();
            }

            const double norm = std::sqrt(result[0] * result[0] + result[1] * result[1]
                                        + result[2] * result[2] + result[3] * result[3]);
            if (!(norm > 1.0e-12))
                return a;
            return osg::Quatd(result[0] / norm, result[1] / norm,
                              result[2] / norm, result[3] / norm);
        }

        // Значение трека на момент time (кадры отсортированы); вне диапазона —
        // крайний кадр.
        struct TrackSample
        {
            osg::Quatd rotation;
            osg::Vec3d translation;
        };

        TrackSample SampleTrack(const std::vector<Keyframe>& keys, double time)
        {
            TrackSample sample;
            if (keys.empty())
                return sample;

            if (time <= keys.front().time)
            {
                sample.rotation = keys.front().rotation;
                sample.translation = keys.front().translation;
                return sample;
            }
            if (time >= keys.back().time)
            {
                sample.rotation = keys.back().rotation;
                sample.translation = keys.back().translation;
                return sample;
            }

            auto iter = std::upper_bound(keys.begin(), keys.end(), time,
                                         [](double value, const Keyframe& key)
                                         { return value < key.time; });
            const Keyframe& before = *(iter - 1);
            const Keyframe& after = *iter;

            const double span = after.time - before.time;
            const double alpha = span > 0.0 ? (time - before.time) / span : 0.0;
            sample.rotation = SlerpQuat(before.rotation, after.rotation, alpha);
            sample.translation = before.translation
                               + (after.translation - before.translation) * alpha;
            return sample;
        }
    } // namespace

    AnimationPlayer::AnimationPlayer(const skel::Skeleton& skeleton)
        : skeleton_(skeleton)
    {
        rootBase_ = skeleton_.world_root_position;

        const size_t count = skeleton_.bones.size();
        bindOrientations_.reserve(count);
        trackIndexPerBone_.assign(count, -1);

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

        trackIndexPerBone_.assign(skeleton_.bones.size(), -1);
        if (clip_ != nullptr)
        {
            for (size_t track = 0; track < clip_->tracks.size(); ++track)
            {
                auto found = boneIndexById_.find(clip_->tracks[track].boneId);
                if (found != boneIndexById_.end())
                    trackIndexPerBone_[found->second] = static_cast<int>(track);
            }
        }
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
        const double clipDuration = duration();
        time_ = std::clamp(time, 0.0, clipDuration);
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

        const double duration = clip_->duration;
        if (!(duration > 0.0))
            return;

        time_ += speed_ * deltaTime;
        if (loop_)
            time_ = std::fmod(time_, duration);
        else
            time_ = std::min(time_, duration);
    }

    void AnimationPlayer::evaluate(double time, std::vector<BonePose>& out) const
    {
        out.clear();
        const size_t count = skeleton_.bones.size();
        out.resize(count);

        // Корень: база плеера плюс смещение трека корня; ориентация — bind.
        TrackSample rootSample;
        if (clip_ != nullptr && !clip_->root.empty())
            rootSample = SampleTrack(clip_->root, time);

        out[rootIndex_].position = rootBase_ + rootSample.translation;
        out[rootIndex_].localOrientation = bindOrientations_[rootIndex_];
        out[rootIndex_].worldOrientation = bindOrientations_[rootIndex_];

        evaluateBone(skeleton_.skeleton, rootIndex_, out, time);
    }

    void AnimationPlayer::evaluateBone(const skel::Bone& bone, size_t index,
                                       std::vector<BonePose>& out, double time) const
    {
        for (const skel::Bone& child : bone.get_child())
        {
            auto found = boneIndexById_.find(std::string(child.get_id().c_str()));
            if (found == boneIndexById_.end())
                continue;   // кость не в bones — в FK не участвует
            const size_t childIndex = found->second;

            const osg::Vec3d parentPosition = out[index].position;
            const osg::Quatd parentWorld = out[index].worldOrientation;

            out[childIndex].position = parentPosition + parentWorld * child.get_length();

            const int track = trackIndexPerBone_[childIndex];
            if (clip_ != nullptr && track >= 0)
            {
                const TrackSample sample = SampleTrack(clip_->tracks[track].keys, time);
                out[childIndex].localOrientation = sample.rotation;
            }
            else
            {
                out[childIndex].localOrientation = bindOrientations_[childIndex];
            }
            // Мировая ориентация — локальная затем родительская: в записи
            // osgMath произведение a * b означает «сначала a, затем b»,
            // поэтому мир = local * parentWorld (как в ChainFk и адаптере).
            out[childIndex].worldOrientation = out[childIndex].localOrientation * parentWorld;

            evaluateBone(child, childIndex, out, time);
        }
    }
} // namespace anim