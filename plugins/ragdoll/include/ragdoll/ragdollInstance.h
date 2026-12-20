#pragma once

// RagdollInstance — одна физическая модель персонажа (спецификация § 7).
// Владеет динамическим состоянием физических тел; профиль использует, но не
// владеет им. Физические тела создаются при activate() и освобождаются через
// JoltPhysicsBackend при destroy().
//
// Состояния: Inactive -> Active (activate), Active -> Stable (по критериям
// стабилизации или принудительно), любое -> PendingRemoval (destroy).
// Переход Stable -> Active не предусмотрен: повторная активация возвращает false.

#include "ragdollProfile.h"
#include "ragdollTypes.h"

namespace ragdoll
{
    class SkeletonAdapter;

    class RagdollInstance
    {
    public:
        RagdollInstance(RagdollHandle handle, const RagdollProfile& profile,
                        SkeletonAdapter& skeleton);
        ~RagdollInstance();

        RagdollInstance(const RagdollInstance&) = delete;
        RagdollInstance& operator=(const RagdollInstance&) = delete;

        RagdollHandle handle() const;
        InstanceState state() const;
        const RagdollProfile& profile() const;
        SkeletonAdapter& skeleton() const;

        // Inactive -> Active. Тела создаются по текущей позе скелета.
        // motion == nullptr — скорости берутся у адаптера (readMotion), а при их
        // отсутствии считаются нулевыми. false — экземпляр не в состоянии Inactive.
        bool activate(const RagdollInitialMotion* motion);

        // Внешние воздействия; false — экземпляр не в состоянии Active.
        // Сила и момент действуют один шаг физики; импульс меняет скорость сразу.
        bool applyForce(RagdollBodyId body, const osg::Vec3d& force);
        bool applyForceAt(RagdollBodyId body, const osg::Vec3d& force,
                          const osg::Vec3d& worldPoint);
        bool applyTorque(RagdollBodyId body, const osg::Vec3d& torque);
        bool applyImpulse(RagdollBodyId body, const osg::Vec3d& impulse);
        bool applyImpulseAt(RagdollBodyId body, const osg::Vec3d& impulse,
                            const osg::Vec3d& worldPoint);
        bool applyAngularImpulse(RagdollBodyId body, const osg::Vec3d& impulse);

        // Начало и конец фиксированного шага физики (вызывает менеджер, § 14.2):
        // в начале — накопленные силы, в конце — критерии стабилизации и запоминание
        // преобразований тел (previous <- current).
        void beginStep();
        void endStep();

        // Переход в Stable (§ 15): forced — принудительная стабилизация.
        void stabilize(bool forced);

        // destroy(): помечает экземпляр PendingRemoval и освобождает его тела.
        void markPendingRemoval();

        // Записывает позу в скелет (§ 10.6): alpha — коэффициент интерполяции
        // между предыдущим и текущим шагами физики.
        void writePose(double alpha) const;

    private:
        RagdollHandle handle_;
        const RagdollProfile& profile_;
        SkeletonAdapter& skeleton_;
        InstanceState state_ = InstanceState::Inactive;

        SkeletonPose previous_;      // преобразования тел на предыдущем шаге физики
        SkeletonPose current_;       // на текущем шаге
    };
} // namespace ragdoll
