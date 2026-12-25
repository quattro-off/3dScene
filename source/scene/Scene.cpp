#include "Scene.h"

#include <osg/Vec3d>

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdoll/ragdollManager.h"
#endif

namespace scene
{
    Scene::~Scene()
    {
        shutdown();
    }

    bool Scene::addSkeleton(const char* file)
    {
        // Первая загрузка: то же, что loadSkeleton, но поколение остаётся 0
        // (GUI v1.0 § 11.3.2).
        if (!loadSkeleton(file))
            return false;
        generation_ = 0;
        return true;
    }

    bool Scene::loadSkeleton(const std::string& path, std::string* error)
    {
        // Загрузка в отдельный объект: при ошибке текущий скелет, адаптер
        // и источник анимации остаются нетронутыми (GUI v1.0 § 11.3.2).
        auto skeleton = std::make_unique<skel::Skeleton>();
        if (!skeleton->load(path.c_str()))
        {
            if (error != nullptr)
                *error = "не удалось загрузить скелет: " + path;
            return false;
        }

        // Экземпляры старого скелета уничтожаются до подмены: адаптер и
        // скелет становятся недействительными (спецификация Ragdoll § 5.4).
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (!skeletons_.empty() && skeletons_[0].adapter != nullptr && plugin_ != nullptr)
            plugin_->manager().destroyAllFor(*skeletons_[0].adapter);
#endif

        if (skeletons_.empty())
        {
            SkeletonEntry entry;
            entry.skeleton = std::move(skeleton);
#if defined(SCENE3D_BUILD_RAGDOLL)
            // Адаптер создаётся сразу после загрузки: профиль проверяется против bind pose.
            entry.adapter = ragdoll::createSkeletonAdapter(*entry.skeleton);
#endif
#if defined(SCENE3D_BUILD_ANIMATION) && defined(SCENE3D_BUILD_RAGDOLL)
            if (entry.adapter != nullptr)
                entry.animation = std::make_unique<anim::AnimationSource>(
                    *entry.skeleton, *entry.adapter);
#endif
            skeletons_.push_back(std::move(entry));
        }
        else
        {
            SkeletonEntry& entry = skeletons_[0];
            entry.skeleton = std::move(skeleton);
#if defined(SCENE3D_BUILD_RAGDOLL)
            entry.adapter = ragdoll::createSkeletonAdapter(*entry.skeleton);
#endif
#if defined(SCENE3D_BUILD_ANIMATION) && defined(SCENE3D_BUILD_RAGDOLL)
            if (entry.adapter != nullptr)
                entry.animation = std::make_unique<anim::AnimationSource>(
                    *entry.skeleton, *entry.adapter);
#endif
        }

        skeletonPath_ = path;
        ++generation_;
        return true;
    }

#if defined(SCENE3D_BUILD_ANIMATION)
    anim::AnimationSource* Scene::animationSource()
    {
        return skeletons_.empty() ? nullptr : skeletons_[0].animation.get();
    }
#endif

    bool Scene::initialize()
    {
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (plugin_ != nullptr)
            return true;

        plugin_ = ragdoll::createRagdollPlugin();
        if (plugin_ == nullptr)
            return false;

        if (!plugin_->initialize(*this))
        {
            ragdoll::destroyRagdollPlugin(plugin_);
            plugin_ = nullptr;
            return false;
        }

        // Статический пол: сетка сцены лежит в плоскости y = 0, для физики пол
        // регистрируется отдельной плоскостью.
        plugin_->manager().addStaticPlane(osg::Vec3d(0.0, 1.0, 0.0), osg::Vec3d(0.0, 0.0, 0.0));
#else
        // Без плагина инициализировать нечего.
#endif
        return true;
    }

    void Scene::update(double deltaTime)
    {
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (plugin_ != nullptr)
            plugin_->update(deltaTime);
#else
        (void)deltaTime;
#endif
    }

    void Scene::shutdown()
    {
#if defined(SCENE3D_BUILD_RAGDOLL)
        // Плагин останавливается до уничтожения скелетов: хост вызывает shutdown(),
        // пока адаптеры и скелеты ещё существуют.
        if (plugin_ != nullptr)
        {
            plugin_->shutdown();
            ragdoll::destroyRagdollPlugin(plugin_);
            plugin_ = nullptr;
        }
#endif
    }

    size_t Scene::skeletonCount() const
    {
        return skeletons_.size();
    }

    skel::Skeleton* Scene::skeleton(size_t index)
    {
        return index < skeletons_.size() ? skeletons_[index].skeleton.get() : nullptr;
    }

#if defined(SCENE3D_BUILD_RAGDOLL)
    ragdoll::SkeletonAdapter* Scene::skeletonAdapter(size_t index)
    {
        return index < skeletons_.size() ? skeletons_[index].adapter.get() : nullptr;
    }
#endif
} // namespace scene
