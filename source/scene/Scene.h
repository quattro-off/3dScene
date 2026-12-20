#pragma once

// Хост сцены (спецификация Ragdoll § 5.4): владеет скелетами и плагином Ragdoll,
// реализует ragdoll::IRagdollScene. Scene::update(deltaTime) — единственная точка,
// из которой вызывается физика; вне её позы скелетов меняет только источник позы.
//
// Сборка без плагина (SCENE3D_BUILD_RAGDOLL=OFF): класс остаётся владельцем
// скелетов, методы плагина — пустые, поведение приложения не меняется.
// Зависимости: skeleton.h; с плагином — открытые заголовки ragdoll/.

#include <cstddef>
#include <memory>
#include <vector>

#include "skeleton.h"

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/iRagdollScene.h"
#include "ragdoll/skeletonAdapter.h"
#endif

namespace scene
{
    class Scene
#if defined(SCENE3D_BUILD_RAGDOLL)
        : public ragdoll::IRagdollScene
#endif
    {
    public:
        Scene() = default;
        ~Scene();

        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        // Загружает skeleton.xml и создаёт для скелета адаптер Ragdoll.
        // false — файл не загрузился, скелет не добавляется.
        bool addSkeleton(const char* file);

        // Создаёт и инициализирует плагин Ragdoll и регистрирует в нём статический
        // пол (плоскость y = 0, там же, где сетка сцены). Повторный вызов без
        // shutdown() ничего не делает. Без плагина — пустая операция.
        // false — инициализация не удалась.
        bool initialize();

        // Стадия обновления: шаг кадра в секундах, передаётся плагину.
        void update(double deltaTime);

        // Останавливает плагин и освобождает его — до уничтожения скелетов.
        // Деструктор вызывает сам; после shutdown() возможен новый initialize().
        void shutdown();

        // Число скелетов, которыми владеет сцена.
#if defined(SCENE3D_BUILD_RAGDOLL)
        size_t skeletonCount() const override;
#else
        size_t skeletonCount() const;
#endif

        // Скелет по индексу; nullptr — индекс вне диапазона.
        skel::Skeleton* skeleton(size_t index);

#if defined(SCENE3D_BUILD_RAGDOLL)
        // Адаптер скелета по индексу; nullptr — индекс вне диапазона.
        ragdoll::SkeletonAdapter* skeletonAdapter(size_t index) override;
#endif

    private:
        // Скелет и его адаптер: адаптер не владеет скелетом и уничтожается раньше.
        struct SkeletonEntry
        {
            std::unique_ptr<skel::Skeleton> skeleton;
#if defined(SCENE3D_BUILD_RAGDOLL)
            std::unique_ptr<ragdoll::SkeletonAdapter> adapter;
#endif
        };

        std::vector<SkeletonEntry> skeletons_;
#if defined(SCENE3D_BUILD_RAGDOLL)
        ragdoll::IRagdollPlugin* plugin_ = nullptr;    // nullptr — плагин не создан или остановлен
#endif
    };
} // namespace scene
