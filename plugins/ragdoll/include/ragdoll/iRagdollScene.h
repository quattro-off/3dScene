#pragma once

// Интерфейс доступа плагина Ragdoll к данным сцены (спецификация § 5.2).
// Реализуется хостом сцены (source/scene/Scene.h): плагин не получает прямого
// доступа к внутренним контейнерам сцены.

#include <cstddef>

namespace ragdoll
{
    class SkeletonAdapter;

    class IRagdollScene
    {
    public:
        virtual ~IRagdollScene() = default;

        // Число скелетов, которыми владеет сцена.
        virtual size_t skeletonCount() const = 0;

        // Адаптер скелета по индексу; nullptr — индекс вне диапазона.
        virtual SkeletonAdapter* skeletonAdapter(size_t index) = 0;
    };
} // namespace ragdoll
