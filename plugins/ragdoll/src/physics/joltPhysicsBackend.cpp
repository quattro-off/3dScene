#include "joltPhysicsBackend.h"

#include "joltMath.h"
#include <osg/mathCompat.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Geometry/Plane.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/PlaneShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>
#include <Jolt/Physics/EPhysicsUpdateError.h>
#include <Jolt/Physics/PhysicsSettings.h>

#include <algorithm>
#include <cstdarg>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <utility>

namespace ragdoll
{
    namespace
    {
        // Число backend в процессе: Jolt инициализируется при создании первого
        // и завершается после уничтожения последнего (регистрация типов глобальна
        // для процесса).
        int g_backendCount = 0;

        // Сообщения Jolt (несовпадение конфигурации, ошибки) --- в stderr; без
        // подстановки обработчика они уходят в заглушку.
        void Trace(const char* format, ...)
        {
            std::va_list args;
            va_start(args, format);
            std::fprintf(stderr, "Jolt Physics: ");
            std::vfprintf(stderr, format, args);
            std::fprintf(stderr, "\n");
            va_end(args);
        }

#ifdef JPH_ENABLE_ASSERTS
        // Сработавшее утверждение Jolt (в Debug они включены) --- в stderr.
        // true --- остановиться на точке прерывания.
        bool AssertFailed(const char* expression, const char* message, const char* file,
                          JPH::uint line)
        {
            std::fprintf(stderr, "Jolt Physics: assertion '%s' failed at %s:%u%s%s\n",
                         expression, file, line,
                         message != nullptr ? ": " : "", message != nullptr ? message : "");
            return true;
        }
#endif

        // Временный буфер шага физики; при нехватке Jolt переходит на malloc.
        constexpr size_t cTempAllocatorSize = 16u * 1024u * 1024u;

        bool fail(std::string& error, const std::string& message)
        {
            error = message;
            return false;
        }

        // Ключ тела в таблицах обработчика контактов.
        uint32_t keyOf(const JPH::BodyID& body)
        {
            return body.GetIndexAndSequenceNumber();
        }

        // Удаляет тела из системы и уничтожает их. Ограничения система не снимает:
        // вызывающий код удаляет их раньше.
        void destroyBodies(JPH::PhysicsSystem& system, const std::vector<JPH::BodyID>& bodies)
        {
            JPH::BodyInterface& interface = system.GetBodyInterface();
            for (const JPH::BodyID& body : bodies)
            {
                if (body.IsInvalid()) continue;
                if (interface.IsAdded(body)) interface.RemoveBody(body);
                interface.DestroyBody(body);
            }
        }

        // Радиус скругления прямоугольника: стандартный, но не больше меньшего
        // полуразмера (Jolt вычитает его из полуразмеров и требует положительный остаток).
        float convexRadiusOf(const JPH::Vec3& halfExtents)
        {
            return std::min(JPH::cDefaultConvexRadius, halfExtents.ReduceMin());
        }

        // Примитив коллайдера (§ 13.1).
        JPH::Ref<JPH::Shape> createPrimitive(const ColliderSettings& collider, double segmentLength,
                                             std::string& error)
        {
            switch (collider.type)
            {
            case ColliderType::Box:
                if (!(collider.halfExtents[0] > 0.0) || !(collider.halfExtents[1] > 0.0) ||
                    !(collider.halfExtents[2] > 0.0))
                {
                    fail(error, "box half extents must be positive");
                    return nullptr;
                }
                {
                    const JPH::Vec3 halfExtents = toJoltDirection(collider.halfExtents);
                    return new JPH::BoxShape(halfExtents, convexRadiusOf(halfExtents));
                }

            case ColliderType::Sphere:
                if (!(collider.radius > 0.0))
                {
                    fail(error, "sphere radius must be positive");
                    return nullptr;
                }
                return new JPH::SphereShape(float(collider.radius));

            case ColliderType::Capsule:
                // Полная длина с полусферами равна сегменту; ось --- Y рамки тела.
                if (!(segmentLength > 2.0 * collider.radius))
                {
                    fail(error, "capsule radius must be less than half the segment length");
                    return nullptr;
                }
                return new JPH::CapsuleShape(float(0.5 * segmentLength - collider.radius),
                                             float(collider.radius));
            }
            fail(error, "unknown collider type");
            return nullptr;
        }

        // Коллайдер тела (§ 10.4, § 12.4): примитив, смещённый так, чтобы начало
        // рамки тела совпало с суставом, а центр масс --- с центром примитива.
        JPH::Ref<JPH::Shape> createCollider(const BodySettings& body, std::string& error)
        {
            // Капсула центрирована на середине сегмента.
            const osg::Vec3d center = body.collider.type == ColliderType::Capsule
                                          ? osg::Vec3d(0.0, 0.5 * body.segmentLength, 0.0)
                                          : body.collider.position;
            JPH::Ref<JPH::Shape> primitive = createPrimitive(body.collider, body.segmentLength, error);
            if (primitive == nullptr) return nullptr;
            return new JPH::RotatedTranslatedShape(toJoltDirection(center), JPH::Quat::sIdentity(),
                                                   primitive);
        }

        // Явный тензор инерции профиля --- в матрицу Jolt: диагональ --- моменты
        // инерции, вне диагонали Jolt хранит центробежные моменты с обратным знаком
        // (MassProperties.cpp), четвёртый диагональный элемент --- единица.
        JPH::Mat44 toJoltInertia(const osg::Matrixd& tensor)
        {
            JPH::Mat44 inertia = JPH::Mat44::sIdentity();
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                    inertia(row, column) = float(row == column ? tensor(row, column)
                                                               : -tensor(row, column));
            return inertia;
        }

        // Перекрываются ли коллайдеры тел a и b в позе pose (средствами Jolt).
        bool collidersOverlap(const RagdollProfile& profile, const std::vector<JPH::Ref<JPH::Shape>>& shapes,
                              const SkeletonPose& pose, size_t a, size_t b)
        {
            const size_t indices[2] = {a, b};
            JPH::Mat44 centers[2];
            for (int k = 0; k < 2; ++k)
            {
                const BodyTransform& transform = pose[indices[k]];
                const osg::Vec3d center = transform.position +
                                          transform.orientation * profile.bodies[indices[k]].centerOfMass;
                centers[k] = JPH::Mat44::sRotationTranslation(toJolt(transform.orientation),
                                                              toJoltDirection(center));
            }

            JPH::CollideShapeSettings settings;
            settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;
            settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
            JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> collector;
            JPH::CollisionDispatch::sCollideShapeVsShape(shapes[a], shapes[b], JPH::Vec3::sReplicate(1.0f),
                                                         JPH::Vec3::sReplicate(1.0f), centers[0], centers[1],
                                                         JPH::SubShapeIDCreator(), JPH::SubShapeIDCreator(),
                                                         settings, collector);
            return collector.HadHit();
        }

        // Фильтр self-collision (§ 13.3): таблица пар тел профиля, подгруппы ---
        // тела профиля. Группа у каждого экземпляра своя, поэтому тела разных
        // экземпляров сталкиваются, а внутри экземпляра действует таблица.
        // nullptr — соединение или исключённая пара называет тело, которого нет в профиле;
        // текст — в error.
        JPH::Ref<JPH::GroupFilterTable> createGroupFilter(const RagdollProfile& profile,
                                                          const std::vector<JPH::Ref<JPH::Shape>>& shapes,
                                                          std::string& error)
        {
            const size_t count = profile.bodies.size();
            const auto subgroup = [](size_t body) { return JPH::CollisionGroup::SubGroupID(body); };
            // Подгруппа тела по идентификатору; false — тела нет.
            const auto subgroupOf = [&](const std::string& id, JPH::CollisionGroup::SubGroupID& group)
            {
                const size_t body = profile.bodyIndex(id);
                group = JPH::CollisionGroup::SubGroupID(body);
                return body < count;
            };
            JPH::Ref<JPH::GroupFilterTable> filter = new JPH::GroupFilterTable(JPH::uint(count));

            // Непосредственно соединённые сегменты.
            for (const JointSettings& joint : profile.joints)
            {
                JPH::CollisionGroup::SubGroupID parent = 0;
                JPH::CollisionGroup::SubGroupID child = 0;
                if (!subgroupOf(joint.parent, parent) || !subgroupOf(joint.child, child))
                {
                    fail(error, "joint '" + joint.parent + "' -> '" + joint.child +
                                "': the joint names a body that is not in the profile");
                    return nullptr;
                }
                filter->DisableCollision(child, parent);
            }

            // Сегменты, коллайдеры которых перекрываются в bind pose.
            const SkeletonPose& bindPose = profile.bindPose;
            if (bindPose.size() == count)
            {
                for (size_t a = 0; a < count; ++a)
                    for (size_t b = a + 1; b < count; ++b)
                        if (filter->IsCollisionEnabled(subgroup(a), subgroup(b)) &&
                            collidersOverlap(profile, shapes, bindPose, a, b))
                            filter->DisableCollision(subgroup(a), subgroup(b));
            }

            // Пары, явно исключённые профилем.
            for (const auto& pair : profile.disabledCollisionPairs)
            {
                JPH::CollisionGroup::SubGroupID a = 0;
                JPH::CollisionGroup::SubGroupID b = 0;
                if (!subgroupOf(pair.first, a) || !subgroupOf(pair.second, b))
                {
                    fail(error, "the excluded collision pair '" + pair.first + "' / '" + pair.second +
                                "' names a body that is not in the profile");
                    return nullptr;
                }
                filter->DisableCollision(a, b);
            }
            return filter;
        }
    }

    // Тела и ограничения одного экземпляра в Jolt.
    struct JoltPhysicsBackend::InstanceRecord
    {
        RagdollHandle handle;
        const RagdollProfile* profile = nullptr;
        JPH::CollisionGroup::GroupID group = JPH::CollisionGroup::cInvalidGroup;
        std::vector<JPH::BodyID> bodies;                     // по индексу тела в профиле
        std::vector<JPH::Ref<JPH::Constraint>> constraints;
        uint64_t contactEvents = 0;                          // добавления и удаления контактов
    };

    // Статическое тело окружения; слот с поколением в handle. Форма принадлежит слоту:
    // тело держит на неё ссылку.
    struct JoltPhysicsBackend::StaticRecord
    {
        uint32_t generation = 0;
        bool used = false;
        JPH::BodyID body;
        JPH::Ref<JPH::Shape> shape;
    };

    // Формы и фильтр self-collision, общие для экземпляров одного профиля.
    struct JoltPhysicsBackend::ProfileAssets
    {
        size_t useCount = 0;
        std::vector<JPH::Ref<JPH::Shape>> shapes;            // по индексу тела
        JPH::Ref<JPH::GroupFilterTable> groupFilter;
    };

    // Обработчик событий контактов Jolt (§ 13.2): счётчики, точки контактов и события
    // по экземплярам --- их использует критерий стабильности контактов (§ 15.2).
    struct JoltPhysicsBackend::ContactTracker final : JPH::ContactListener
    {
        explicit ContactTracker(JoltPhysicsBackend& backend)
            : backend_(backend)
        {
        }

        // Счётчики и точки --- за один шаг; вызывается перед PhysicsSystem::Update.
        void beginStep()
        {
            added = 0;
            removed = 0;
            points.clear();
            normals.clear();
        }

        void OnContactAdded(const JPH::Body& first, const JPH::Body& second,
                            const JPH::ContactManifold& manifold, JPH::ContactSettings&) override
        {
            ++added;
            collect(manifold);
            note(first.GetID());
            note(second.GetID());
        }

        void OnContactPersisted(const JPH::Body&, const JPH::Body&, const JPH::ContactManifold& manifold,
                                JPH::ContactSettings&) override
        {
            collect(manifold);
        }

        void OnContactRemoved(const JPH::SubShapeIDPair& pair) override
        {
            ++removed;
            note(pair.GetBody1ID());
            note(pair.GetBody2ID());
        }

        size_t added = 0;
        size_t removed = 0;
        std::vector<osg::Vec3d> points;
        std::vector<osg::Vec3d> normals;

    private:
        // Тело принадлежит экземпляру --- у экземпляра было событие контакта.
        void note(const JPH::BodyID& body)
        {
            const auto found = backend_.bodyOwners_.find(keyOf(body));
            if (found != backend_.bodyOwners_.end()) ++found->second->contactEvents;
        }

        void collect(const JPH::ContactManifold& manifold)
        {
            const osg::Vec3d normal = fromJoltDirection(manifold.mWorldSpaceNormal);
            for (uint32_t i = 0; i < manifold.mRelativeContactPointsOn1.size(); ++i)
            {
                points.push_back(fromJolt(manifold.GetWorldSpaceContactPointOn1(i)));
                normals.push_back(normal);
            }
        }

        JoltPhysicsBackend& backend_;
    };

    JoltPhysicsBackend::JoltPhysicsBackend()
    {
        if (g_backendCount++ != 0)
            return;

        // Порядок обязателен: распределитель памяти --- до любых вызовов Jolt,
        // затем обработчики сообщений, фабрика классов и регистрация типов.
        JPH::RegisterDefaultAllocator();
        JPH::Trace = &Trace;
        JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = &AssertFailed;)
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }

    JoltPhysicsBackend::~JoltPhysicsBackend()
    {
        destroy();
        if (--g_backendCount != 0)
            return;

        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }

    bool JoltPhysicsBackend::create(const WorldParameters& parameters, std::string& error)
    {
        if (physicsSystem_)
            return true;

        auto layers = std::make_unique<CollisionLayers>();
        auto system = std::make_unique<JPH::PhysicsSystem>();
        if (!JoltWorldBuilder::setup(*system, *layers, parameters, error))
            return false;

        tempAllocator_ = std::make_unique<JPH::TempAllocatorImplWithMallocFallback>(JPH::uint(cTempAllocatorSize));
        jobSystem_ = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);
        contactTracker_ = std::make_unique<ContactTracker>(*this);
        system->SetContactListener(contactTracker_.get());
        system->SetGravity(toJoltDirection(parameters.gravity));

        layers_ = std::move(layers);
        physicsSystem_ = std::move(system);
        return true;
    }

    void JoltPhysicsBackend::destroy()
    {
        if (!physicsSystem_)
            return;

        // Ограничения снимаются с системы до удаления их тел.
        for (std::unique_ptr<InstanceRecord>& instance : instances_)
        {
            if (!instance) continue;
            for (const JPH::Ref<JPH::Constraint>& constraint : instance->constraints)
                if (constraint != nullptr) physicsSystem_->RemoveConstraint(constraint);
            destroyBodies(*physicsSystem_, instance->bodies);
        }
        instances_.clear();
        bodyOwners_.clear();
        for (std::unique_ptr<StaticRecord>& record : staticBodies_)
            if (record && record->used) destroyBodies(*physicsSystem_, {record->body});
        staticBodies_.clear();
        assets_.clear();

        // PhysicsSystem ссылается на аллокатор, обработчик контактов и таблицы слоёв ---
        // уничтожается раньше них.
        physicsSystem_.reset();
        jobSystem_.reset();
        tempAllocator_.reset();
        contactTracker_.reset();
        layers_.reset();
        nextGroup_ = 1;
        freeGroups_.clear();
        lastStepSeconds_ = 0.0;
    }

    bool JoltPhysicsBackend::isCreated() const
    {
        return physicsSystem_ != nullptr;
    }

    void JoltPhysicsBackend::setGravity(const osg::Vec3d& gravity)
    {
        if (physicsSystem_) physicsSystem_->SetGravity(toJoltDirection(gravity));
    }

    JoltPhysicsBackend::InstanceRecord* JoltPhysicsBackend::find(RagdollHandle instance)
    {
        for (const std::unique_ptr<InstanceRecord>& record : instances_)
            if (record && record->handle == instance)
                return record.get();
        return nullptr;
    }

    const JoltPhysicsBackend::InstanceRecord* JoltPhysicsBackend::find(RagdollHandle instance) const
    {
        for (const std::unique_ptr<InstanceRecord>& record : instances_)
            if (record && record->handle == instance)
                return record.get();
        return nullptr;
    }

    JoltPhysicsBackend::StaticRecord* JoltPhysicsBackend::find(StaticBodyHandle handle)
    {
        if (!handle.isValid() || handle.index >= staticBodies_.size()) return nullptr;
        StaticRecord& record = *staticBodies_[handle.index];
        if (!record.used || record.generation != handle.generation) return nullptr;
        return &record;
    }

    JPH::BodyID JoltPhysicsBackend::bodyOf(RagdollHandle instance, RagdollBodyId body) const
    {
        const InstanceRecord* record = find(instance);
        if (record == nullptr || body >= record->bodies.size()) return JPH::BodyID();
        return record->bodies[body];
    }

    JPH::CollisionGroup::GroupID JoltPhysicsBackend::allocateGroup()
    {
        if (!freeGroups_.empty())
        {
            const JPH::CollisionGroup::GroupID group = freeGroups_.back();
            freeGroups_.pop_back();
            return group;
        }
        return nextGroup_++;
    }

    void JoltPhysicsBackend::releaseGroup(JPH::CollisionGroup::GroupID group)
    {
        freeGroups_.push_back(group);
    }

    JoltPhysicsBackend::ProfileAssets* JoltPhysicsBackend::acquireAssets(const RagdollProfile& profile,
                                                                         std::string& error)
    {
        const auto found = assets_.find(&profile);
        if (found != assets_.end())
        {
            ++found->second->useCount;
            return found->second.get();
        }

        auto assets = std::make_unique<ProfileAssets>();
        for (size_t i = 0; i < profile.bodies.size(); ++i)
        {
            const BodySettings& body = profile.bodies[i];
            JPH::Ref<JPH::Shape> shape = createCollider(body, error);
            if (shape == nullptr)
            {
                fail(error, "body '" + body.id + "': " + error);
                return nullptr;
            }

            // Если инерция не задана явно, движок вычисляет её по коллайдеру: она
            // должна быть положительной (§ 12.4).
            if (!body.hasInertia)
            {
                const JPH::MassProperties properties = shape->GetMassProperties();
                if (!(properties.mMass > 0.0f) || !(properties.mInertia(0, 0) > 0.0f) ||
                    !(properties.mInertia(1, 1) > 0.0f) || !(properties.mInertia(2, 2) > 0.0f))
                {
                    fail(error, "body '" + body.id + "': the collider has no positive mass or inertia");
                    return nullptr;
                }
            }
            assets->shapes.push_back(shape);
        }
        assets->groupFilter = createGroupFilter(profile, assets->shapes, error);
        if (assets->groupFilter == nullptr) return nullptr;

        assets->useCount = 1;
        ProfileAssets* result = assets.get();
        assets_[&profile] = std::move(assets);
        return result;
    }

    void JoltPhysicsBackend::releaseAssets(const RagdollProfile& profile)
    {
        const auto found = assets_.find(&profile);
        if (found == assets_.end()) return;
        if (--found->second->useCount == 0) assets_.erase(found);
    }

    bool JoltPhysicsBackend::createInstanceBodies(RagdollHandle instance, const RagdollProfile& profile,
                                                  const SkeletonPose& pose, const RagdollInitialMotion& motion,
                                                  std::string& error)
    {
        if (!isCreated())
            return fail(error, "the physics world is not created");
        if (!instance.isValid())
            return fail(error, "the instance handle is invalid");
        if (find(instance) != nullptr)
            return fail(error, "the instance already has bodies");
        if (pose.size() != profile.bodies.size())
            return fail(error, "the pose does not match the profile");

        const bool hasMotion = !motion.linear.empty() || !motion.angular.empty();
        if (hasMotion && (motion.linear.size() != pose.size() || motion.angular.size() != pose.size()))
            return fail(error, "the motion does not match the profile");
        for (const BodyTransform& transform : pose)
            if (!osg::isFinite(transform.position) || !osg::isValid(transform.orientation))
                return fail(error, "the pose contains non-finite values");

        // Группы фильтра столкновений --- 32-битные; последняя зарезервирована.
        if (freeGroups_.empty() && nextGroup_ == JPH::CollisionGroup::cInvalidGroup)
            return fail(error, "the collision groups are exhausted");

        // Формы и фильтр self-collision --- общие для экземпляров одного профиля.
        ProfileAssets* assets = acquireAssets(profile, error);
        if (assets == nullptr) return false;

        auto record = std::make_unique<InstanceRecord>();
        record->handle = instance;
        record->profile = &profile;
        record->group = allocateGroup();
        record->bodies.reserve(pose.size());

        // При ошибке созданные тела уничтожаются, группа и активы профиля освобождаются.
        const auto rollback = [&](const std::string& message)
        {
            destroyBodies(*physicsSystem_, record->bodies);
            for (const JPH::BodyID& body : record->bodies) bodyOwners_.erase(keyOf(body));
            releaseGroup(record->group);
            releaseAssets(profile);
            return fail(error, message);
        };

        // Тело: Jolt принимает положение начала тела (не центра масс) и сам ставит
        // центр масс по коллайдеру (§ 12.4). Начало системы координат тела --- сустав,
        // ориентация --- рамка тела, поэтому Body::GetWorldTransform() возвращает
        // рамку тела целиком (§ 10.4).
        JPH::BodyInterface& interface = physicsSystem_->GetBodyInterface();
        for (size_t i = 0; i < pose.size(); ++i)
        {
            const BodySettings& settings = profile.bodies[i];
            const BodyTransform& transform = pose[i];

            JPH::BodyCreationSettings creation(assets->shapes[i], toJolt(transform.position),
                                               toJolt(transform.orientation),
                                               JPH::EMotionType::Dynamic, cMovingLayer);
            creation.mAllowSleeping = false;              // (§ 12.4): момент остановки определяет StabilizationManager
            creation.mFriction = float(settings.friction);
            creation.mRestitution = float(settings.restitution);
            creation.mLinearDamping = float(settings.linearDamping);
            creation.mAngularDamping = float(settings.angularDamping);
            creation.mMaxLinearVelocity = float(settings.maxLinearVelocity);
            creation.mMaxAngularVelocity = float(settings.maxAngularVelocity);
            creation.mCollisionGroup = JPH::CollisionGroup(assets->groupFilter, record->group,
                                                           JPH::CollisionGroup::SubGroupID(i));

            creation.mMassPropertiesOverride.mMass = float(settings.mass);
            if (settings.hasInertia)
            {
                creation.mMassPropertiesOverride.mInertia = toJoltInertia(settings.inertia);
                creation.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
            }
            else
            {
                creation.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            }

            const JPH::BodyID body = interface.CreateAndAddBody(creation, JPH::EActivation::Activate);
            if (body.IsInvalid())
                return rollback("the physics world is full (limit of rigid bodies)");
            record->bodies.push_back(body);
            bodyOwners_[keyOf(body)] = record.get();

            if (hasMotion)
                interface.SetLinearAndAngularVelocity(body, toJoltDirection(motion.linear[i]),
                                                       toJoltDirection(motion.angular[i]));
        }

        if (!JoltConstraintFactory::create(*physicsSystem_, profile, record->bodies, pose,
                                           record->constraints, error))
            return rollback(error);

        instances_.push_back(std::move(record));
        return true;
    }

    bool JoltPhysicsBackend::hasInstance(RagdollHandle instance) const
    {
        return find(instance) != nullptr;
    }

    void JoltPhysicsBackend::setInstanceStatic(RagdollHandle instance)
    {
        InstanceRecord* record = find(instance);
        if (record == nullptr) return;

        // Неподвижные тела решатель ограничений не обрабатывает: ограничения снимаются.
        for (const JPH::Ref<JPH::Constraint>& constraint : record->constraints)
            if (constraint != nullptr) physicsSystem_->RemoveConstraint(constraint);
        record->constraints.clear();

        JPH::BodyInterface& interface = physicsSystem_->GetBodyInterface();
        for (const JPH::BodyID& body : record->bodies)
        {
            interface.SetMotionType(body, JPH::EMotionType::Static, JPH::EActivation::DontActivate);
            interface.SetObjectLayer(body, cStaticLayer);
        }
    }

    void JoltPhysicsBackend::removeInstanceBodies(RagdollHandle instance)
    {
        if (!physicsSystem_) return;

        std::unique_ptr<InstanceRecord> record;
        for (auto it = instances_.begin(); it != instances_.end(); ++it)
        {
            if (*it && (*it)->handle == instance)
            {
                record = std::move(*it);
                instances_.erase(it);
                break;
            }
        }
        if (!record) return;

        for (const JPH::Ref<JPH::Constraint>& constraint : record->constraints)
            if (constraint != nullptr) physicsSystem_->RemoveConstraint(constraint);
        record->constraints.clear();

        destroyBodies(*physicsSystem_, record->bodies);
        for (const JPH::BodyID& body : record->bodies) bodyOwners_.erase(keyOf(body));
        releaseGroup(record->group);
        releaseAssets(*record->profile);
    }

    JoltPhysicsBackend::StaticRecord* JoltPhysicsBackend::addStaticBody(JPH::Ref<JPH::Shape> shape,
                                                                        const osg::Vec3d& position,
                                                                        const osg::Quatd& rotation,
                                                                        StaticBodyHandle& handle)
    {
        handle = StaticBodyHandle::invalid();
        if (!physicsSystem_ || shape == nullptr) return nullptr;
        if (!osg::isFinite(position) || !osg::isValid(rotation)) return nullptr;

        // Первый свободный слот; если его нет --- новый.
        size_t index = staticBodies_.size();
        for (size_t i = 0; i < staticBodies_.size(); ++i)
        {
            if (staticBodies_[i] && !staticBodies_[i]->used)
            {
                index = i;
                break;
            }
        }
        if (index == staticBodies_.size()) staticBodies_.push_back(std::make_unique<StaticRecord>());
        StaticRecord& record = *staticBodies_[index];

        osg::Quatd orientation = rotation;
        osg::normalize(orientation);
        JPH::BodyCreationSettings creation(shape, toJolt(position), toJolt(orientation),
                                           JPH::EMotionType::Static, cStaticLayer);
        const JPH::BodyID body = physicsSystem_->GetBodyInterface().CreateAndAddBody(
            creation, JPH::EActivation::DontActivate);
        if (body.IsInvalid()) return nullptr;

        record.used = true;
        record.body = body;
        record.shape = std::move(shape);
        handle = StaticBodyHandle{uint32_t(index), record.generation};
        return &record;
    }

    StaticBodyHandle JoltPhysicsBackend::addStaticPlane(const osg::Vec3d& normal, const osg::Vec3d& point)
    {
        StaticBodyHandle handle;
        const double length = normal.length();
        if (!(length > 0.0) || !osg::isFinite(point)) return StaticBodyHandle::invalid();

        const JPH::Vec3 direction = toJoltDirection(normal / length);
        JPH::Ref<JPH::Shape> shape = new JPH::PlaneShape(JPH::Plane::sFromPointAndNormal(toJolt(point), direction));
        addStaticBody(std::move(shape), osg::Vec3d(0.0, 0.0, 0.0), osg::Quatd(), handle);
        return handle;
    }

    StaticBodyHandle JoltPhysicsBackend::addStaticBox(const osg::Vec3d& center, const osg::Quatd& rotation,
                                                      const osg::Vec3d& halfExtents)
    {
        StaticBodyHandle handle;
        if (!(halfExtents[0] > 0.0) || !(halfExtents[1] > 0.0) || !(halfExtents[2] > 0.0))
            return StaticBodyHandle::invalid();

        const JPH::Vec3 extents = toJoltDirection(halfExtents);
        JPH::Ref<JPH::Shape> shape = new JPH::BoxShape(extents, convexRadiusOf(extents));
        addStaticBody(std::move(shape), center, rotation, handle);
        return handle;
    }

    StaticBodyHandle JoltPhysicsBackend::addStaticSphere(const osg::Vec3d& center, double radius)
    {
        StaticBodyHandle handle;
        if (!(radius > 0.0)) return StaticBodyHandle::invalid();

        JPH::Ref<JPH::Shape> shape = new JPH::SphereShape(float(radius));
        addStaticBody(std::move(shape), center, osg::Quatd(), handle);
        return handle;
    }

    StaticBodyHandle JoltPhysicsBackend::addStaticCapsule(const osg::Vec3d& center, const osg::Quatd& rotation,
                                                          double halfHeight, double radius)
    {
        StaticBodyHandle handle;
        if (!(halfHeight > 0.0) || !(radius > 0.0)) return StaticBodyHandle::invalid();

        JPH::Ref<JPH::Shape> shape = new JPH::CapsuleShape(float(halfHeight), float(radius));
        addStaticBody(std::move(shape), center, rotation, handle);
        return handle;
    }

    void JoltPhysicsBackend::removeStaticBody(StaticBodyHandle handle)
    {
        StaticRecord* record = find(handle);
        if (record == nullptr) return;

        destroyBodies(*physicsSystem_, {record->body});
        record->body = JPH::BodyID();
        record->shape = nullptr;
        record->used = false;
        ++record->generation;              // прежний handle больше не действует
    }

    void JoltPhysicsBackend::removeAllStaticBodies()
    {
        for (std::unique_ptr<StaticRecord>& record : staticBodies_)
        {
            if (!record || !record->used) continue;
            destroyBodies(*physicsSystem_, {record->body});
            record->body = JPH::BodyID();
            record->shape = nullptr;
            record->used = false;
            ++record->generation;
        }
    }

    bool JoltPhysicsBackend::hasStaticBody(StaticBodyHandle handle) const
    {
        if (!handle.isValid() || handle.index >= staticBodies_.size()) return false;
        const StaticRecord& record = *staticBodies_[handle.index];
        return record.used && record.generation == handle.generation;
    }

    void JoltPhysicsBackend::applyForce(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& force)
    {
        const JPH::BodyID id = bodyOf(instance, body);
        if (!id.IsInvalid()) physicsSystem_->GetBodyInterfaceNoLock().AddForce(id, toJoltDirection(force));
    }

    void JoltPhysicsBackend::applyForceAt(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& force,
                                          const osg::Vec3d& worldPoint)
    {
        const JPH::BodyID id = bodyOf(instance, body);
        if (!id.IsInvalid())
            physicsSystem_->GetBodyInterfaceNoLock().AddForce(id, toJoltDirection(force), toJolt(worldPoint));
    }

    void JoltPhysicsBackend::applyTorque(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& torque)
    {
        const JPH::BodyID id = bodyOf(instance, body);
        if (!id.IsInvalid()) physicsSystem_->GetBodyInterfaceNoLock().AddTorque(id, toJoltDirection(torque));
    }

    void JoltPhysicsBackend::applyImpulse(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& impulse)
    {
        const JPH::BodyID id = bodyOf(instance, body);
        if (!id.IsInvalid()) physicsSystem_->GetBodyInterfaceNoLock().AddImpulse(id, toJoltDirection(impulse));
    }

    void JoltPhysicsBackend::applyImpulseAt(RagdollHandle instance, RagdollBodyId body, const osg::Vec3d& impulse,
                                            const osg::Vec3d& worldPoint)
    {
        const JPH::BodyID id = bodyOf(instance, body);
        if (!id.IsInvalid())
            physicsSystem_->GetBodyInterfaceNoLock().AddImpulse(id, toJoltDirection(impulse), toJolt(worldPoint));
    }

    void JoltPhysicsBackend::applyAngularImpulse(RagdollHandle instance, RagdollBodyId body,
                                                 const osg::Vec3d& impulse)
    {
        const JPH::BodyID id = bodyOf(instance, body);
        if (!id.IsInvalid())
            physicsSystem_->GetBodyInterfaceNoLock().AddAngularImpulse(id, toJoltDirection(impulse));
    }

    bool JoltPhysicsBackend::step(double fixedTimestep, int substeps)
    {
        if (!physicsSystem_ || !(fixedTimestep > 0.0) || substeps < 1) return false;

        contactTracker_->beginStep();
        const auto start = std::chrono::steady_clock::now();
        const JPH::EPhysicsUpdateError result = physicsSystem_->Update(float(fixedTimestep), substeps,
                                                                       tempAllocator_.get(), jobSystem_.get());
        lastStepSeconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        return result == JPH::EPhysicsUpdateError::None;
    }

    double JoltPhysicsBackend::lastStepSeconds() const
    {
        return lastStepSeconds_;
    }

    void JoltPhysicsBackend::readInstancePose(RagdollHandle instance, SkeletonPose& pose) const
    {
        pose.clear();
        const InstanceRecord* record = find(instance);
        if (record == nullptr) return;

        JPH::BodyInterface& interface = physicsSystem_->GetBodyInterfaceNoLock();
        pose.resize(record->bodies.size());
        for (size_t i = 0; i < pose.size(); ++i)
        {
            const JPH::RMat44 transform = interface.GetWorldTransform(record->bodies[i]);
            pose[i].position = fromJolt(transform.GetTranslation());
            pose[i].orientation = fromJolt(transform.GetRotation().GetQuaternion());
            osg::normalize(pose[i].orientation);
        }
    }

    void JoltPhysicsBackend::readInstanceConstraints(RagdollHandle instance,
                                                     std::vector<JPH::Ref<JPH::Constraint>>& constraints) const
    {
        constraints.clear();
        const InstanceRecord* record = find(instance);
        if (record == nullptr) return;

        constraints.assign(record->constraints.begin(), record->constraints.end());
    }

    void JoltPhysicsBackend::readInstanceMotion(RagdollHandle instance, SkeletonMotion& motion) const
    {
        motion.linear.clear();
        motion.angular.clear();
        const InstanceRecord* record = find(instance);
        if (record == nullptr) return;

        JPH::BodyInterface& interface = physicsSystem_->GetBodyInterfaceNoLock();
        motion.linear.reserve(record->bodies.size());
        motion.angular.reserve(record->bodies.size());
        for (const JPH::BodyID& body : record->bodies)
        {
            motion.linear.push_back(fromJoltDirection(interface.GetLinearVelocity(body)));
            motion.angular.push_back(fromJoltDirection(interface.GetAngularVelocity(body)));
        }
    }

    void JoltPhysicsBackend::readInstanceCentersOfMass(RagdollHandle instance,
                                                       std::vector<osg::Vec3d>& centers) const
    {
        centers.clear();
        const InstanceRecord* record = find(instance);
        if (record == nullptr) return;

        JPH::BodyInterface& interface = physicsSystem_->GetBodyInterfaceNoLock();
        centers.reserve(record->bodies.size());
        for (const JPH::BodyID& body : record->bodies)
            centers.push_back(fromJolt(interface.GetCenterOfMassPosition(body)));
    }

    uint64_t JoltPhysicsBackend::instanceContactEvents(RagdollHandle instance) const
    {
        const InstanceRecord* record = find(instance);
        return record != nullptr ? record->contactEvents : 0;
    }

    size_t JoltPhysicsBackend::lastStepContactsAdded() const
    {
        return contactTracker_ != nullptr ? contactTracker_->added : 0;
    }

    size_t JoltPhysicsBackend::lastStepContactsRemoved() const
    {
        return contactTracker_ != nullptr ? contactTracker_->removed : 0;
    }

    void JoltPhysicsBackend::readContactPoints(std::vector<osg::Vec3d>& points,
                                               std::vector<osg::Vec3d>& normals) const
    {
        points.clear();
        normals.clear();
        if (contactTracker_ == nullptr) return;
        points = contactTracker_->points;
        normals = contactTracker_->normals;
    }
} // namespace ragdoll
