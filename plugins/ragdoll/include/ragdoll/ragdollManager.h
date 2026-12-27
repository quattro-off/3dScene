#pragma once

// RagdollManager управляет всеми экземплярами Ragdoll в рамках одной сцены
// (спецификация § 6): создание, удаление, обновление физических состояний,
// внешние силы и импульсы, статическое окружение и статистика.
//
// Время жизни (§ 5.3): сцена владеет плагином, плагин — менеджером, менеджер —
// экземплярами. Адаптер и скелет живут дольше всех связанных с ними экземпляров:
// перед удалением или повторной загрузкой скелета приложение вызывает
// destroyAllFor().

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "ragdollInstance.h"
#include "ragdollTypes.h"

namespace ragdoll
{
    class JoltPhysicsBackend;

    class RagdollManager
    {
    public:
        RagdollManager();
        ~RagdollManager();

        RagdollManager(const RagdollManager&) = delete;
        RagdollManager& operator=(const RagdollManager&) = delete;

        // Экземпляр в состоянии Inactive для скелета адаптера. Профиль проверяется
        // на соответствие скелету; при ошибке — недействительный handle и текст в lastError().
        // Один скелет — один экземпляр (§ 16.4): пока экземпляр не уничтожен, создать
        // для того же адаптера другой нельзя.
        RagdollHandle create(const RagdollProfile& profile, SkeletonAdapter& skeleton);

        // Помечает экземпляр PendingRemoval и освобождает его тела.
        // Вызов изнутри update() завершается в конце этого update().
        void destroy(RagdollHandle handle);

        // Уничтожает все экземпляры, связанные с адаптером.
        void destroyAllFor(SkeletonAdapter& skeleton);

        // nullptr — недействительный или устаревший handle.
        RagdollInstance* get(RagdollHandle handle);

        // Перечисление экземпляров менеджера — для хоста (например, списка
        // редактора, GUI-спецификация § 13.2): в порядке слотов, без PendingRemoval.
        // instanceAt: nullptr — индекс вне диапазона.
        size_t instanceCount() const;
        RagdollInstance* instanceAt(size_t index);
        const RagdollInstance* instanceAt(size_t index) const;

        // Физика: аккумулятор времени, фиксированные шаги, стабилизация, запись поз
        // (§ 14.1, § 14.2). Шаг и подшаги — из профиля первого активного экземпляра:
        // физический шаг один для всей сцены. Отрицательное или нечисловое deltaTime
        // приравнивается к нулю; за кадр выполняется не более maxStepsPerFrame шагов.
        void update(double deltaTime);

        // Inactive -> Active. Тела создаются по текущей позе скелета.
        // motion == nullptr — скорости берутся у адаптера (readMotion), а при их
        // отсутствии считаются нулевыми. false — экземпляр не в состоянии Inactive.
        bool activate(RagdollHandle handle, const RagdollInitialMotion* motion = nullptr);

        // Внешние воздействия: только для Active, иначе false. body — индекс тела в профиле.
        // Сила и момент действуют один шаг физики; импульс меняет скорость сразу.
        bool applyForce(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& force);
        bool applyForceAt(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& force,
                          const osg::Vec3d& worldPoint);
        bool applyTorque(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& torque);
        bool applyImpulse(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse);
        bool applyImpulseAt(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse,
                            const osg::Vec3d& worldPoint);
        bool applyAngularImpulse(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse);

        // Статическое окружение, общее для всех экземпляров.
        // rotation — ориентация фигуры; ось капсулы — локальная ось Y.
        StaticBodyHandle addStaticPlane(const osg::Vec3d& normal, const osg::Vec3d& point);
        StaticBodyHandle addStaticBox(const osg::Vec3d& center, const osg::Quatd& rotation,
                                      const osg::Vec3d& halfExtents);
        StaticBodyHandle addStaticSphere(const osg::Vec3d& center, double radius);
        StaticBodyHandle addStaticCapsule(const osg::Vec3d& center, const osg::Quatd& rotation,
                                          double halfHeight, double radius);
        void removeStaticBody(StaticBodyHandle handle);

        size_t inactiveCount() const;
        size_t activeCount() const;
        size_t stableCount() const;
        const RagdollStatistics& statistics() const;
        const std::string& lastError() const;

        // Снимок состояния для отладочной визуализации (§ 17).
        void collectDebugData(RagdollDebugData& data) const;

        // Уничтожает все экземпляры и статические тела; вызывается при shutdown()
        // плагина, пока скелеты сцены ещё существуют.
        void clear();

    private:
        // Слот экземпляра: поколение растёт при удалении, устаревший handle не находит новый.
        struct Slot
        {
            uint32_t generation = 0;
            std::unique_ptr<RagdollInstance> instance;    // nullptr — слот свободен
        };

        RagdollInstance* find(RagdollHandle handle) const;

        // Слот index-го экземпляра перечисления (без PendingRemoval); nullptr —
        // индекс вне диапазона.
        const Slot* slotAt(size_t index) const;

        // Число экземпляров в состоянии.
        size_t countInState(InstanceState state) const;

        // Освобождает слот экземпляра в состоянии PendingRemoval.
        void erase(size_t index);
        void finishPendingRemovals();

        std::unique_ptr<JoltPhysicsBackend> backend_;
        std::vector<Slot> slots_;
        std::vector<size_t> freeSlots_;
        std::vector<RagdollInstance*> active_;    // активные экземпляры текущего кадра
        double accumulator_ = 0.0;
        bool updating_ = false;
        RagdollStatistics statistics_;
        std::string lastError_;
    };
} // namespace ragdoll
