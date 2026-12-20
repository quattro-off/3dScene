#pragma once

// Внутренний заголовок физического ядра плагина Ragdoll: JoltPhysicsBackend и его
// вспомогательные классы (спецификация § 12, § 13, § 15). Типы Jolt Physics
// появляются только в этом заголовке и в *.cpp физического ядра; в открытые
// заголовки (include/ragdoll) они не попадают. Физическое ядро не зависит от
// SDL3, OpenGL и ImGui.

#include <memory>
#include <string>
#include <vector>

#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/Reference.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Constraints/Constraint.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "ragdoll/ragdollProfile.h"
#include "ragdoll/ragdollTypes.h"

namespace ragdoll
{
    // Единственная точка взаимодействия подсистемы с Jolt Physics (§ 12.2): владеет
    // PhysicsSystem, создаёт тела и ограничения экземпляров и статические примитивы,
    // применяет внешние воздействия, выполняет шаг симуляции и отдаёт преобразования
    // тел. Экземпляры идентифицируются по RagdollHandle, тела — по индексу в профиле.
    // Backend не меняет тела экземпляра вне команд соответствующего RagdollInstance.
    class JoltPhysicsBackend
    {
    public:
        // Параметры мира, общие для всех экземпляров.
        struct WorldParameters
        {
            osg::Vec3d gravity{0.0, -9.81, 0.0};
            int maxRigidBodies = 1024;
            int maxConstraints = 2048;
        };

        // Инициализирует Jolt при создании первого backend в процессе: распределитель
        // памяти, обработчики сообщений, фабрика классов, RegisterTypes(). При
        // уничтожении последнего backend — обратный порядок (UnregisterTypes(),
        // уничтожение фабрики).
        JoltPhysicsBackend();
        ~JoltPhysicsBackend();

        JoltPhysicsBackend(const JoltPhysicsBackend&) = delete;
        JoltPhysicsBackend& operator=(const JoltPhysicsBackend&) = delete;

        // Создаёт PhysicsSystem, временный аллокатор и однопоточный JobSystem.
        bool create(const WorldParameters& parameters);
        void destroy();
        bool isCreated() const;

        // Тела и ограничения экземпляра по позе скелета и начальным скоростям.
        // Вызывается при переходе экземпляра Inactive -> Active.
        bool createInstanceBodies(RagdollHandle instance, const RagdollProfile& profile,
                                  const SkeletonPose& pose, const RagdollInitialMotion& motion);

        // Переводит тела экземпляра в неподвижное состояние (Stable, § 15.3).
        void setInstanceStatic(RagdollHandle instance);

        // Удаляет тела и ограничения экземпляра (destroy(), shutdown()).
        void removeInstanceBodies(RagdollHandle instance);

        // Статическое окружение, общее для всех экземпляров (§ 13.4).
        bool addStaticPlane(StaticBodyHandle handle, const osg::Vec3d& normal,
                            const osg::Vec3d& point);
        bool addStaticBox(StaticBodyHandle handle, const osg::Vec3d& center,
                          const osg::Quatd& rotation, const osg::Vec3d& halfExtents);
        bool addStaticSphere(StaticBodyHandle handle, const osg::Vec3d& center, double radius);
        // Ось капсулы — локальная ось Y.
        bool addStaticCapsule(StaticBodyHandle handle, const osg::Vec3d& center,
                              const osg::Quatd& rotation, double halfHeight, double radius);
        void removeStaticBody(StaticBodyHandle handle);

        // Внешние воздействия к телам Active-экземпляра (§ 6.2).
        void applyForce(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& force);
        void applyForceAt(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& force,
                          const osg::Vec3d& worldPoint);
        void applyTorque(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& torque);
        void applyImpulse(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& impulse);
        void applyImpulseAt(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& impulse,
                            const osg::Vec3d& worldPoint);
        void applyAngularImpulse(RagdollHandle instance, RagdollBodyId body,
                                 const osg::Vec3d& impulse);

        // Шаг симуляции: fixedTimestep в секундах (в Jolt передаётся как float),
        // substeps — число шагов столкновений.
        bool step(double fixedTimestep, int substeps);

        // Текущие мировые преобразования тел экземпляра (не интерполированные).
        void readInstancePose(RagdollHandle instance, SkeletonPose& pose) const;

    private:
        // Тела и ограничения одного экземпляра; наполнение — в joltPhysicsBackend.cpp.
        struct InstanceRecord;
        // Статическое тело окружения.
        struct StaticRecord;

        std::unique_ptr<JPH::PhysicsSystem> physicsSystem_;
        std::unique_ptr<JPH::TempAllocator> tempAllocator_;
        std::unique_ptr<JPH::JobSystem> jobSystem_;
        std::vector<std::unique_ptr<InstanceRecord>> instances_;
        std::vector<std::unique_ptr<StaticRecord>> staticBodies_;
    };

    // Настройка PhysicsSystem при создании: широкая фаза, границы мира, слои
    // столкновений и фильтр self-collision (§ 13.2, § 13.3).
    class JoltWorldBuilder
    {
    public:
        JoltWorldBuilder() = delete;

        // false — ошибка, текст — в error.
        static bool setup(JPH::PhysicsSystem& physicsSystem,
                          const JoltPhysicsBackend::WorldParameters& parameters,
                          std::string& error);
    };

    // Суставные ограничения из профиля (§ 12.3): SixDOF, Hinge, SwingTwist; рамки
    // ограничений — по анатомическим осям § 10.7, углы — в радианах.
    class JoltConstraintFactory
    {
    public:
        JoltConstraintFactory() = delete;

        // bodies — тела экземпляра в порядке профиля. false — какое-то из соединений
        // создать не удалось.
        static bool create(JPH::PhysicsSystem& physicsSystem, const RagdollProfile& profile,
                           const std::vector<JPH::BodyID>& bodies,
                           std::vector<JPH::Ref<JPH::Constraint>>& constraints);
    };

    // Критерии перехода в Stable и принудительная стабилизация (§ 15).
    class StabilizationManager
    {
    public:
        StabilizationManager() = delete;

        // Условия покоя (§ 15.2): скорости всех тел ниже порогов, перемещение и
        // поворот за время подтверждения меньше порогов.
        static bool isResting(const StabilizationSettings& settings,
                              const SkeletonPose& before, const SkeletonPose& now,
                              const SkeletonMotion& velocities);

        // Принудительно (§ 15.4): экземпляр Active дольше maxActiveTime или центр
        // масс какого-либо тела ниже killHeight.
        static bool isForced(const StabilizationSettings& settings, double activeTime,
                             const SkeletonPose& current);
    };
} // namespace ragdoll
