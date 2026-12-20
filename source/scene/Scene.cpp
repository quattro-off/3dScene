#include "scene/Scene.h"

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
        auto skeleton = std::make_unique<skel::Skeleton>();
        if (!skeleton->load(file))
            return false;

        SkeletonEntry entry;
        entry.skeleton = std::move(skeleton);
#if defined(SCENE3D_BUILD_RAGDOLL)
        // Адаптер создаётся сразу после загрузки: профиль проверяется против bind pose.
        entry.adapter = ragdoll::createSkeletonAdapter(*entry.skeleton);
#endif
        skeletons_.push_back(std::move(entry));
        return true;
    }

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
