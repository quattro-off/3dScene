#pragma once

// Внутренний заголовок физического ядра плагина Ragdoll: JoltPhysicsBackend и его
// вспомогательные классы (спецификация § 12, § 13, § 15). Типы Jolt Physics
// появляются только в этом заголовке и в *.cpp физического ядра; в открытые
// заголовки (include/ragdoll) они не попадают. Физическое ядро не зависит от
// SDL3, OpenGL и ImGui.

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/Reference.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Constraints/Constraint.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "ragdoll/ragdollProfile.h"
#include "ragdoll/ragdollTypes.h"

namespace ragdoll
{
    // Слои объектов (§ 13.2): неподвижные тела --- окружение и Stable-экземпляры,
    // подвижные --- тела Active-экземпляров. Неподвижные с неподвижными не
    // сталкиваются.
    constexpr JPH::ObjectLayer cStaticLayer = 0;
    constexpr JPH::ObjectLayer cMovingLayer = 1;
    constexpr uint32_t cObjectLayerCount = 2;
    constexpr JPH::BroadPhaseLayer cStaticBroadPhaseLayer(0);
    constexpr JPH::BroadPhaseLayer cMovingBroadPhaseLayer(1);
    constexpr uint32_t cBroadPhaseLayerCount = 2;

    // Единственная точка взаимодействия подсистемы с Jolt Physics (§ 12.2): владеет
    // PhysicsSystem, создаёт тела и ограничения экземпляров и статические примитивы,
    // применяет внешние воздействия, выполняет шаг симуляции и отдаёт преобразования
    // тел. Экземпляры идентифицируются по RagdollHandle, тела --- по индексу в профиле.
    // Backend не меняет тела экземпляра вне команд соответствующего RagdollInstance.
    // Все вызовы --- из одного потока приложения, вне PhysicsSystem::Update.
    class JoltPhysicsBackend
    {
        friend class JoltWorldBuilder;

    public:
        // Параметры мира, общие для всех экземпляров.
        struct WorldParameters
        {
            osg::Vec3d gravity{0.0, -9.81, 0.0};
            int maxRigidBodies = 8192;       // 500 экземпляров по 16 тел (ТЗ § 12, п. 14)
            int maxStaticBodies = 1024;
            int maxConstraints = 16384;
            int maxBodyPairs = 262144;                // пары тел широкого этапа за шаг: около 200 на лежащий экземпляр
            int maxContactConstraints = 20480;         // контактные точки за подшаг: около 40 на лежащий экземпляр

            // Итерации решателя ограничений за подшаг (PhysicsSettings движка; умолчания
            // Jolt --- 10 и 2). Подобраны по падениям typeV на пол (спецификация § 22,
            // ТЗ § 12, п. 7, п. 10) вместе с числом подшагов профиля (8): расхождение
            // суставных точек до 4 мм, превышение пределов до 4 градусов в момент удара,
            // тело успокаивается за 3--8 с. При умолчаниях Jolt и двух подшагах в покое
            // на полу сохраняются расхождение до 1,5 см, превышение до 11 градусов и
            // вращение кистей около 1,4 рад/с.
            int velocityIterations = 15;
            int positionIterations = 8;
        };

        // Инициализирует Jolt при создании первого backend в процессе: распределитель
        // памяти, обработчики сообщений, фабрика классов, RegisterTypes(). При
        // уничтожении последнего backend --- обратный порядок (UnregisterTypes(),
        // уничтожение фабрики).
        JoltPhysicsBackend();
        ~JoltPhysicsBackend();

        JoltPhysicsBackend(const JoltPhysicsBackend&) = delete;
        JoltPhysicsBackend& operator=(const JoltPhysicsBackend&) = delete;

        // Создаёт PhysicsSystem, временный аллокатор и однопоточный JobSystem.
        // false --- ошибка, текст --- в error.
        bool create(const WorldParameters& parameters, std::string& error);
        void destroy();
        bool isCreated() const;

        // Гравитация мира (общая для всех экземпляров).
        void setGravity(const osg::Vec3d& gravity);

        // Тела и ограничения экземпляра по позе скелета и начальным скоростям (§ 12.4).
        // pose --- мировые преобразования рамок тел (начало --- сустав управляющей кости);
        // motion --- скорости центров масс и угловые, по числу тел либо пустые (нулевые).
        // Профиль должен жить дольше экземпляра. Вызывается при переходе экземпляра
        // Inactive -> Active. false --- тела не созданы (не хватает места, некорректный
        // коллайдер или ограничение), текст --- в error; уже созданные тела уничтожаются.
        bool createInstanceBodies(RagdollHandle instance, const RagdollProfile& profile,
                                  const SkeletonPose& pose, const RagdollInitialMotion& motion,
                                  std::string& error);
        bool hasInstance(RagdollHandle instance) const;

        // Переводит тела экземпляра в неподвижное состояние (Stable, § 15.3): для
        // активных экземпляров они остаются твёрдыми препятствиями. Суставные
        // ограничения снимаются --- неподвижным телам решатель не нужен.
        void setInstanceStatic(RagdollHandle instance);

        // Удаляет тела и ограничения экземпляра (destroy(), shutdown()).
        void removeInstanceBodies(RagdollHandle instance);

        // Статическое окружение, общее для всех экземпляров (§ 13.4). Тело занимает
        // первый свободный слот; недействительный handle --- неверные параметры или мир
        // не создан. removeStaticBody() делает handle недействительным.
        StaticBodyHandle addStaticPlane(const osg::Vec3d& normal, const osg::Vec3d& point);
        StaticBodyHandle addStaticBox(const osg::Vec3d& center, const osg::Quatd& rotation,
                                      const osg::Vec3d& halfExtents);
        StaticBodyHandle addStaticSphere(const osg::Vec3d& center, double radius);
        // Ось капсулы --- локальная ось Y; halfHeight --- половина высоты цилиндрической части.
        StaticBodyHandle addStaticCapsule(const osg::Vec3d& center, const osg::Quatd& rotation,
                                          double halfHeight, double radius);
        void removeStaticBody(StaticBodyHandle handle);
        void removeAllStaticBodies();
        bool hasStaticBody(StaticBodyHandle handle) const;

        // Внешние воздействия к телам экземпляра (§ 6.2). Силы действуют до
        // ближайшего шага физики (Jolt обнуляет их после шага), импульсы меняют скорость сразу.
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
        // substeps --- число шагов столкновений. false --- шаг не выполнен или переполнились
        // буферы контактов. Время шага --- в lastStepSeconds().
        bool step(double fixedTimestep, int substeps);
        double lastStepSeconds() const;

        // Текущие мировые преобразования рамок тел экземпляра (не интерполированные).
        void readInstancePose(RagdollHandle instance, SkeletonPose& pose) const;

        // Суставные ограничения экземпляра в порядке соединений профиля; пусто, пока
        // тела не созданы (для тестов и отладочной визуализации).
        void readInstanceConstraints(RagdollHandle instance,
                                     std::vector<JPH::Ref<JPH::Constraint>>& constraints) const;

        // Скорости тел: linear --- центров масс (м/с), angular --- мировые (рад/с).
        void readInstanceMotion(RagdollHandle instance, SkeletonMotion& motion) const;

        // Мировые положения центров масс тел.
        void readInstanceCentersOfMass(RagdollHandle instance, std::vector<osg::Vec3d>& centers) const;

        // События контактов (§ 13.2, § 15.2): число добавлений и удалений контактов тел
        // экземпляра с момента его создания.
        uint64_t instanceContactEvents(RagdollHandle instance) const;

        // События контактов за последний шаг: добавлено и удалено.
        size_t lastStepContactsAdded() const;
        size_t lastStepContactsRemoved() const;

        // Точки и нормали контактов после последнего шага (для отладочной визуализации).
        void readContactPoints(std::vector<osg::Vec3d>& points, std::vector<osg::Vec3d>& normals) const;

    private:
        // Отображение слоёв объектов на слои широкой фазы и пары слоёв. Базовый класс:
        // его конструктор выполняется до построения таблицы «объект --- широкая фаза»,
        // которая снимает с них настройки один раз.
        struct LayerTables
        {
            LayerTables()
            {
                broadPhase.MapObjectToBroadPhaseLayer(cStaticLayer, cStaticBroadPhaseLayer);
                broadPhase.MapObjectToBroadPhaseLayer(cMovingLayer, cMovingBroadPhaseLayer);

                // Пары слоёв в Jolt по умолчанию запрещены: подвижные сталкиваются с
                // подвижными и с неподвижными, неподвижные с неподвижными --- нет.
                objectVsObject.EnableCollision(cMovingLayer, cMovingLayer);
                objectVsObject.EnableCollision(cStaticLayer, cMovingLayer);
            }

            JPH::BroadPhaseLayerInterfaceTable broadPhase{cObjectLayerCount, cBroadPhaseLayerCount};
            JPH::ObjectLayerPairFilterTable objectVsObject{cObjectLayerCount};
        };

        // Таблицы слоёв столкновений. Интерфейсы должны жить дольше PhysicsSystem,
        // поэтому владеет ими backend, а не сборщик мира.
        struct CollisionLayers : LayerTables
        {
            JPH::ObjectVsBroadPhaseLayerFilterTable objectVsBroadPhase;

            CollisionLayers()
                : objectVsBroadPhase(broadPhase, cBroadPhaseLayerCount, objectVsObject, cObjectLayerCount)
            {
            }
        };

        // Тела и ограничения одного экземпляра; наполнение --- в joltPhysicsBackend.cpp.
        struct InstanceRecord;
        // Статическое тело окружения.
        struct StaticRecord;
        // Формы и фильтр self-collision, общие для экземпляров одного профиля.
        struct ProfileAssets;
        // Обработчик событий контактов Jolt.
        struct ContactTracker;

        InstanceRecord* find(RagdollHandle instance);
        const InstanceRecord* find(RagdollHandle instance) const;
        StaticRecord* find(StaticBodyHandle handle);

        // Тело экземпляра по индексу в профиле; недействительный BodyID --- тела нет.
        JPH::BodyID bodyOf(RagdollHandle instance, RagdollBodyId body) const;

        // Группы фильтра self-collision у каждого экземпляра свои; освобождаются
        // вместе с телами.
        JPH::CollisionGroup::GroupID allocateGroup();
        void releaseGroup(JPH::CollisionGroup::GroupID group);

        // Формы и фильтр профиля с учётом пользователей; при нуле освобождаются.
        ProfileAssets* acquireAssets(const RagdollProfile& profile, std::string& error);
        void releaseAssets(const RagdollProfile& profile);

        // Статическое тело с формой shape в свободном слоте; handle получает идентификатор
        // тела. nullptr --- мир не создан или параметры неверны. Форма переходит слоту и
        // живёт, пока живёт тело.
        StaticRecord* addStaticBody(JPH::Ref<JPH::Shape> shape, const osg::Vec3d& position,
                                    const osg::Quatd& rotation, StaticBodyHandle& handle);

        // Члены уничтожаются в порядке, обратном объявлению: интерфейсы слоёв и
        // обработчик контактов --- после PhysicsSystem, которая на них ссылается.
        std::unique_ptr<CollisionLayers> layers_;
        std::unique_ptr<ContactTracker> contactTracker_;
        std::unique_ptr<JPH::PhysicsSystem> physicsSystem_;
        std::unique_ptr<JPH::TempAllocator> tempAllocator_;
        std::unique_ptr<JPH::JobSystem> jobSystem_;
        std::unordered_map<const RagdollProfile*, std::unique_ptr<ProfileAssets>> assets_;
        std::vector<std::unique_ptr<InstanceRecord>> instances_;
        std::unordered_map<uint32_t, InstanceRecord*> bodyOwners_;   // ключ --- BodyID::GetIndexAndSequenceNumber()
        std::vector<std::unique_ptr<StaticRecord>> staticBodies_;
        JPH::CollisionGroup::GroupID nextGroup_ = 1;
        std::vector<JPH::CollisionGroup::GroupID> freeGroups_;
        double lastStepSeconds_ = 0.0;
    };

    // Настройка PhysicsSystem при создании: широкая фаза, границы мира и слои
    // столкновений (§ 13.2).
    class JoltWorldBuilder
    {
    public:
        JoltWorldBuilder() = delete;

        // false --- ошибка, текст --- в error.
        static bool setup(JPH::PhysicsSystem& physicsSystem,
                          const JoltPhysicsBackend::CollisionLayers& layers,
                          const JoltPhysicsBackend::WorldParameters& parameters,
                          std::string& error);
    };

    // Суставные ограничения из профиля (§ 12.3): SixDOF, Hinge, SwingTwist; рамки
    // ограничений --- по анатомическим осям § 10.7, углы --- в радианах.
    class JoltConstraintFactory
    {
    public:
        JoltConstraintFactory() = delete;

        // bodies --- тела экземпляра в порядке профиля, pose --- их мировые
        // преобразования (рамки тел) в момент создания. Рамки ограничений строятся по
        // анатомическим осям bind pose, перенесённым в текущее положение тел, поэтому
        // нулевые углы ограничения соответствуют bind pose (§ 10.7). Ограничения
        // попадают в систему все сразу; false --- какое-то из соединений создать не
        // удалось, текст --- в error, в системе не остаётся ни одного ограничения.
        static bool create(JPH::PhysicsSystem& physicsSystem, const RagdollProfile& profile,
                           const std::vector<JPH::BodyID>& bodies, const SkeletonPose& pose,
                           std::vector<JPH::Ref<JPH::Constraint>>& constraints, std::string& error);
    };

    // Критерии перехода в Stable и принудительная стабилизация (§ 15).
    class StabilizationManager
    {
    public:
        StabilizationManager() = delete;

        // Скорости всех тел ниже порогов (§ 15.2).
        static bool isQuiet(const StabilizationSettings& settings, const SkeletonMotion& velocities);

        // Перемещение и поворот любого тела от позы before к позе now меньше порогов (§ 15.2).
        static bool isMotionless(const StabilizationSettings& settings, const SkeletonPose& before,
                                 const SkeletonPose& now);

        // Условия покоя целиком: isQuiet и isMotionless.
        static bool isResting(const StabilizationSettings& settings, const SkeletonPose& before,
                              const SkeletonPose& now, const SkeletonMotion& velocities);

        // Принудительно (§ 15.4): экземпляр Active дольше maxActiveTime или центр
        // масс какого-либо тела ниже killHeight.
        static bool isForced(const StabilizationSettings& settings, double activeTime,
                             const std::vector<osg::Vec3d>& centersOfMass);
    };
} // namespace ragdoll
