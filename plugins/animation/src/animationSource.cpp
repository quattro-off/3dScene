#include "animation/animationSource.h"

#include "bone.h"
#include "skeleton.h"

#include "ragdoll/skeletonAdapter.h"

namespace anim
{
    AnimationSource::AnimationSource(skel::Skeleton& skeleton,
                                     ragdoll::SkeletonAdapter& adapter)
        : skeleton_(skeleton), adapter_(adapter), player_(skeleton)
    {
        const size_t count = skeleton_.bones.size();
        bindOrientations_.reserve(count);
        for (size_t index = 0; index < count; ++index)
        {
            bindOrientations_.push_back(skeleton_.bones[index]->get_orientation());
            if (skeleton_.bones[index] == &skeleton_.skeleton)
                rootIndex_ = index;
        }
        bindRoot_ = skeleton_.world_root_position;
    }

    bool AnimationSource::update(double deltaTime)
    {
        if (!player_.playing() || player_.clip() == nullptr)
            return false;

        player_.tick(deltaTime);

        std::vector<BonePose> poses;
        player_.evaluate(player_.time(), poses);
        writePoses(poses);

        clock_ += deltaTime;
        adapter_.samplePose(clock_);
        return true;
    }

    void AnimationSource::applyAt(double time)
    {
        player_.seek(time);

        std::vector<BonePose> poses;
        player_.evaluate(player_.time(), poses);
        writePoses(poses);

        // Отсчёт для readMotion(): время должно строго расти.
        clock_ += 1.0 / 60.0;
        adapter_.samplePose(clock_);
    }

    void AnimationSource::resetToBind()
    {
        for (size_t index = 0; index < skeleton_.bones.size(); ++index)
            skeleton_.bones[index]->set_orientation(bindOrientations_[index]);
        skeleton_.world_root_position = bindRoot_;

        player_.stop();

        clock_ += 1.0 / 60.0;
        adapter_.samplePose(clock_);
    }

    void AnimationSource::writePoses(const std::vector<BonePose>& poses)
    {
        const size_t count = std::min(poses.size(), skeleton_.bones.size());
        for (size_t index = 0; index < count; ++index)
            skeleton_.bones[index]->set_orientation(poses[index].localOrientation);

        // Позиция корня: база плеера плюс смещение трека корня уже в позе;
        // world_root_position перезаписывается, накопления нет — плеер
        // использует собственную базу, захваченную при построении.
        if (rootIndex_ < poses.size())
            skeleton_.world_root_position = poses[rootIndex_].position;
    }
} // namespace anim