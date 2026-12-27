#include "animation/animationSource.h"

#include "bone.h"
#include "skeleton.h"

#include "ragdoll/skeletonAdapter.h"

namespace anim
{
    // Шаблон подсистемы анимации (спецификация Animation v1.0, § 2.4): источник
    // хранит bind-позу загруженного скелета и возвращает её по resetToBind().
    // Проигрывание клипов в позу скелета --- TODO.

    AnimationSource::AnimationSource(skel::Skeleton& skeleton,
                                     ragdoll::SkeletonAdapter& adapter)
        : skeleton_(skeleton), adapter_(adapter), player_(skeleton)
    {
        const size_t count = skeleton_.bones.size();
        bindOrientations_.reserve(count);
        for (size_t index = 0; index < count; ++index)
            bindOrientations_.push_back(skeleton_.bones[index]->get_orientation());
        bindRoot_ = skeleton_.world_root_position;
    }

    bool AnimationSource::update(double deltaTime)
    {
        static_cast<void>(deltaTime);
        // TODO(анимация): тик плеера, запись поз в скелет и отсчёт адаптера
        // (спецификация § 4.4).
        return false;
    }

    void AnimationSource::applyAt(double time)
    {
        static_cast<void>(time);
        // TODO(анимация): поза клипа на момент time (прокрутка, стоп).
    }

    void AnimationSource::resetToBind()
    {
        for (size_t index = 0; index < skeleton_.bones.size(); ++index)
            skeleton_.bones[index]->set_orientation(bindOrientations_[index]);
        skeleton_.world_root_position = bindRoot_;

        player_.stop();

        // Скачок позы не должен попасть в скорости readMotion(): отсчёты сбрасываются.
        adapter_.invalidatePoseCache();
    }
} // namespace anim
