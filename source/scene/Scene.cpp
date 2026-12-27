#include "Scene.h"

#include <osg/Vec3d>

#include <string>
#include <utility>

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdoll/ragdollManager.h"
#endif

namespace scene
{
    Scene::~Scene()
    {
        shutdown();
    }

    bool Scene::loadSkeleton(const std::string& path, std::string* error)
    {
        // 1. Загрузка в отдельный объект (GUI v1.0 § 11.3.2): при ошибке текущий
        //    скелет, адаптер и источник анимации остаются нетронутыми. Скелет
        //    загружает ядро проекта — независимо от подсистемы анимации.
        auto skeleton = std::make_unique<skel::Skeleton>();
        std::string reason;
        if (!skel::loadSkeletonFile(path.c_str(), *skeleton, reason))
        {
            if (error != nullptr)
                *error = reason;
            return false;
        }

        // 2. Адаптер и источник анимации строятся для нового скелета до подмены:
        //    bind-позы захватываются из только что загруженного файла.
        SkeletonEntry entry;
        entry.skeleton = std::move(skeleton);
#if defined(SCENE3D_BUILD_RAGDOLL)
        entry.adapter = ragdoll::createSkeletonAdapter(*entry.skeleton);
#if defined(SCENE3D_BUILD_ANIMATION)
        if (entry.adapter != nullptr)
            entry.animation = std::make_unique<anim::AnimationSource>(
                *entry.skeleton, *entry.adapter);
#endif
#endif

        // 3. Экземпляры старого скелета уничтожаются до подмены: адаптер и
        //    скелет становятся недействительными (спецификация Ragdoll § 5.4, § 8.4).
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (plugin_ != nullptr && !skeletons_.empty() && skeletons_[0].adapter != nullptr)
            plugin_->manager().destroyAllFor(*skeletons_[0].adapter);
#endif

        // 4. Подмена в порядке источник -> адаптер -> скелет: каждый прежний
        //    объект уничтожается, пока скелет, на который он ссылается, ещё существует.
        if (skeletons_.empty())
        {
            skeletons_.push_back(std::move(entry));
        }
        else
        {
            SkeletonEntry& current = skeletons_[0];
#if defined(SCENE3D_BUILD_ANIMATION) && defined(SCENE3D_BUILD_RAGDOLL)
            current.animation = std::move(entry.animation);
#endif
#if defined(SCENE3D_BUILD_RAGDOLL)
            current.adapter = std::move(entry.adapter);
#endif
            current.skeleton = std::move(entry.skeleton);
        }

        // 5. Путь и поколение.
        skeletonPath_ = path;
        ++generation_;
        if (error != nullptr)
            error->clear();
        return true;
    }

#if defined(SCENE3D_BUILD_ANIMATION)
    anim::AnimationSource* Scene::animationSource()
    {
#if defined(SCENE3D_BUILD_RAGDOLL)
        return skeletons_.empty() ? nullptr : skeletons_[0].animation.get();
#else
        // Без плагина Ragdoll нет адаптера, на котором построен источник.
        return nullptr;
#endif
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
