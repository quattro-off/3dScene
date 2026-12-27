#pragma once

// Хост сцены (спецификация Ragdoll § 5.4): владеет скелетами и плагином Ragdoll,
// реализует ragdoll::IRagdollScene. Scene::update(deltaTime) — единственная точка,
// из которой вызывается физика; вне её позы скелетов меняет только источник позы.
//
// На старте сцена пуста: скелет не загружается автоматически. Загрузить скелет
// может только подсистема анимации (anim::loadSkeleton) через вкладку Animation
// (спецификация GUI v1.0 § 11.3), поэтому loadSkeleton существует только при
// SCENE3D_BUILD_ANIMATION; без неё сцена остаётся без скелета.
//
// Сборка без плагина (SCENE3D_BUILD_RAGDOLL=OFF): класс остаётся владельцем
// скелетов, методы плагина — пустые, поведение приложения не меняется.
// Зависимости: skeleton.h; с плагином — открытые заголовки ragdoll/;
// с подсистемой анимации — открытые заголовки animation/.

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "skeleton.h"

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/iRagdollScene.h"
#include "ragdoll/skeletonAdapter.h"
#endif

#if defined(SCENE3D_BUILD_ANIMATION)
#include "animation/animationSource.h"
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

#if defined(SCENE3D_BUILD_ANIMATION)
        // Загружает скелет файлом path и заменяет им текущий (GUI v1.0 § 11.3.2):
        // грузит в отдельный объект (при ошибке сцена остаётся прежней, текст
        // причины — в error), уничтожает экземпляры старого скелета, подменяет
        // скелет, адаптер и AnimationSource (bind-позы захватываются заново)
        // и увеличивает поколение.
        bool loadSkeleton(const std::string& path, std::string* error = nullptr);
#endif

        // Путь текущего файла скелета; пуст, пока скелет не загружен.
        const std::string& skeletonPath() const { return skeletonPath_; }

        // Поколение скелета: инкремент при каждой успешной загрузке; 0 — скелет
        // не загружен. Панели сбрасывают состояние по нему.
        size_t skeletonGeneration() const { return generation_; }

#if defined(SCENE3D_BUILD_ANIMATION)
        // Источник анимации текущего скелета; nullptr — скелета нет или подсистема
        // недоступна (скелет без адаптера Ragdoll — плагин не собран).
        anim::AnimationSource* animationSource();
#endif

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

        // Число скелетов, которыми владеет сцена (0 или 1).
#if defined(SCENE3D_BUILD_RAGDOLL)
        size_t skeletonCount() const override;
#else
        size_t skeletonCount() const;
#endif

        // Скелет по индексу; nullptr — индекс вне диапазона (скелет не загружен).
        skel::Skeleton* skeleton(size_t index);

#if defined(SCENE3D_BUILD_RAGDOLL)
        // Адаптер скелета по индексу; nullptr — индекс вне диапазона.
        ragdoll::SkeletonAdapter* skeletonAdapter(size_t index) override;

        // Созданный экземпляр плагина; nullptr — плагин не создан или остановлен.
        // Нужен панели редактора (source/ragdollPanel.h) и отладочной отрисовке.
        ragdoll::IRagdollPlugin* plugin() { return plugin_; }
#endif

    private:
        // Скелет и его адаптер: адаптер не владеет скелетом и уничтожается раньше.
        // Порядок членов — порядок уничтожения: источник анимации (ссылается на
        // адаптер и скелет), адаптер, скелет.
        struct SkeletonEntry
        {
            std::unique_ptr<skel::Skeleton> skeleton;
#if defined(SCENE3D_BUILD_RAGDOLL)
            std::unique_ptr<ragdoll::SkeletonAdapter> adapter;
#endif
#if defined(SCENE3D_BUILD_ANIMATION) && defined(SCENE3D_BUILD_RAGDOLL)
            // Источник анимации построен на адаптере (инвалидирует его отсчёты
            // позы), поэтому существует только вместе с адаптером.
            std::unique_ptr<anim::AnimationSource> animation;
#endif
        };

        std::vector<SkeletonEntry> skeletons_;
        std::string skeletonPath_;
        size_t generation_ = 0;
#if defined(SCENE3D_BUILD_RAGDOLL)
        ragdoll::IRagdollPlugin* plugin_ = nullptr;    // nullptr — плагин не создан или остановлен
#endif
    };
} // namespace scene
