#pragma once

// RagdollInstance — одна физическая модель персонажа (спецификация § 7).
// Профиль экземпляр сохраняет собственной копией: дальнейшие изменения профиля
// вызывающей стороны (в том числе перезагрузка его в тот же объект) на уже
// созданный экземпляр не влияют (GUI-спецификация § 6.2). Физические тела и
// суставные ограничения создаются в физическом ядре при activate() и
// освобождаются при destroy().
//
// Состояния: Inactive -> Active (activate), Active -> Stable (по критериям
// стабилизации или принудительно), любое -> PendingRemoval (destroy).
// Переход Stable -> Active не предусмотрен: повторная активация возвращает false.

#include <string>

#include "ragdollProfile.h"
#include "ragdollTypes.h"

namespace ragdoll
{
    class SkeletonAdapter;
    class JoltPhysicsBackend;

    class RagdollInstance
    {
    public:
        RagdollInstance(RagdollHandle handle, const RagdollProfile& profile,
                        SkeletonAdapter& skeleton, JoltPhysicsBackend& backend);
        ~RagdollInstance();

        RagdollInstance(const RagdollInstance&) = delete;
        RagdollInstance& operator=(const RagdollInstance&) = delete;

        RagdollHandle handle() const;
        InstanceState state() const;
        const RagdollProfile& profile() const;
        SkeletonAdapter& skeleton() const;

        // Inactive -> Active. Тела создаются по текущей позе скелета.
        // motion == nullptr — скорости берутся у адаптера (readMotion), а при их
        // отсутствии считаются нулевыми. false — экземпляр не в состоянии Inactive
        // или тела не созданы; текст — в lastError().
        bool activate(const RagdollInitialMotion* motion);

        // Причина отказа activate().
        const std::string& lastError() const;

        // Внешние воздействия; false — экземпляр не в состоянии Active или индекс
        // тела вне профиля. Сила и момент действуют один шаг физики; импульс меняет
        // скорость сразу.
        bool applyForce(RagdollBodyId body, const osg::Vec3d& force);
        bool applyForceAt(RagdollBodyId body, const osg::Vec3d& force,
                          const osg::Vec3d& worldPoint);
        bool applyTorque(RagdollBodyId body, const osg::Vec3d& torque);
        bool applyImpulse(RagdollBodyId body, const osg::Vec3d& impulse);
        bool applyImpulseAt(RagdollBodyId body, const osg::Vec3d& impulse,
                            const osg::Vec3d& worldPoint);
        bool applyAngularImpulse(RagdollBodyId body, const osg::Vec3d& impulse);

        // Конец фиксированного шага физики (вызывает менеджер, § 14.2): чтение
        // преобразований и скоростей тел, критерии стабилизации (§ 15), запоминание
        // преобразований (previous <- current).
        void endStep(double deltaTime);

        // Переход в Stable (§ 15): forced — принудительная стабилизация.
        void stabilize(bool forced);

        // true — последний переход в Stable был принудительным (§ 15.4).
        bool stabilizationWasForced() const;

        // destroy(): помечает экземпляр PendingRemoval и освобождает его тела.
        // Скелет сохраняет последнюю записанную позу.
        void markPendingRemoval();

        // Записывает позу в скелет (§ 10.6): alpha — коэффициент интерполяции
        // между предыдущим и текущим шагами физики. Для Stable и PendingRemoval
        // ничего не пишет.
        void writePose(double alpha);

    private:
        // Начало нового окна подтверждения покоя (§ 15.2).
        void restartQuietWindow();

        RagdollHandle handle_;
        RagdollProfile profile_;             // собственная копия профиля
        SkeletonAdapter& skeleton_;
        JoltPhysicsBackend& backend_;
        InstanceState state_ = InstanceState::Inactive;
        std::string error_;

        SkeletonPose previous_;      // преобразования тел на предыдущем шаге физики
        SkeletonPose current_;       // на текущем шаге
        SkeletonPose displayed_;     // интерполированная поза для отображения (буфер)
        SkeletonMotion motion_;      // скорости тел на текущем шаге
        std::vector<osg::Vec3d> centersOfMass_;   // центры масс тел на текущем шаге

        double activeTime_ = 0.0;    // время в состоянии Active
        double quietTime_ = 0.0;     // время непрерывно малых скоростей тел
        SkeletonPose quietStart_;    // поза на начало окна подтверждения
        uint64_t quietStartContacts_ = 0;          // события контактов на начало окна
        bool forced_ = false;        // последний переход в Stable был принудительным
    };
} // namespace ragdoll
