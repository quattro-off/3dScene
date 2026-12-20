#pragma once

// Общие типы плагина Ragdoll (спецификация § 6.4): устойчивые идентификаторы,
// состояние экземпляра, мировые преобразования и снимок состояния для
// отладочной визуализации. В открытом заголовке — только osgMath и стандартная
// библиотека; типы Jolt Physics в него не попадают.
//
// Единицы: метры, килограммы, секунды; угловые величины — в радианах.

#include <cstddef>
#include <cstdint>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

namespace ragdoll
{
    // Устойчивый идентификатор экземпляра: индекс слота и поколение. Поколение
    // меняется при удалении экземпляра, поэтому устаревший handle не находит
    // новый экземпляр в том же слоте.
    struct RagdollHandle
    {
        uint32_t index = 0xFFFFFFFFu;
        uint32_t generation = 0;

        bool isValid() const { return index != 0xFFFFFFFFu; }
        static RagdollHandle invalid() { return {}; }

        bool operator==(const RagdollHandle&) const = default;
    };

    // Индекс тела в профиле (0..15).
    using RagdollBodyId = uint8_t;

    // Состояние экземпляра (§ 7.2).
    enum class InstanceState : uint8_t
    {
        Inactive,       // создан, физика не включена, тел нет
        Active,         // идёт физическая симуляция
        Stable,         // конечное состояние: тела неподвижны, поза записана
        PendingRemoval  // помечен destroy(), тела освобождены
    };

    // Устойчивый идентификатор статического тела окружения.
    struct StaticBodyHandle
    {
        uint32_t index = 0xFFFFFFFFu;
        uint32_t generation = 0;

        bool isValid() const { return index != 0xFFFFFFFFu; }
        static StaticBodyHandle invalid() { return {}; }

        bool operator==(const StaticBodyHandle&) const = default;
    };

    // Мировое преобразование: положение и ориентация.
    struct BodyTransform
    {
        osg::Vec3d position;
        osg::Quatd orientation;
    };

    // Скорости по телам профиля: linear — центров масс (м/с), angular — мировые (рад/с).
    struct RagdollInitialMotion
    {
        std::vector<osg::Vec3d> linear;
        std::vector<osg::Vec3d> angular;
    };

    using SkeletonPose = std::vector<BodyTransform>;     // мировые преобразования тел
    using SkeletonMotion = RagdollInitialMotion;

    struct RagdollStatistics
    {
        size_t stepCount = 0;             // шаги физики
        double lastStepSeconds = 0.0;     // время последнего шага физики
        size_t stableForcedCount = 0;     // принудительные переходы в Stable
        size_t contactAdded = 0;          // события контактов за последний шаг
        size_t contactRemoved = 0;
    };

    // Снимок состояния для Debug Renderer (§ 17).
    struct DebugBody
    {
        RagdollHandle instance;
        RagdollBodyId body = 0;
        InstanceState state = InstanceState::Inactive;
        BodyTransform transform;            // текущее, не интерполированное
    };

    struct RagdollDebugData
    {
        std::vector<DebugBody> bodies;
        std::vector<BodyTransform> joints;  // суставные точки и оси ограничений
        std::vector<osg::Vec3d> contactPoints;
        std::vector<osg::Vec3d> contactNormals;
    };
} // namespace ragdoll
