#include "joltPhysicsBackend.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/RegisterTypes.h>

#include <cstdarg>
#include <cstdio>

namespace ragdoll
{
    namespace
    {
        // Число backend в процессе: Jolt инициализируется при создании первого
        // и завершается после уничтожения последнего (регистрация типов глобальна
        // для процесса).
        int g_backendCount = 0;

        // Сообщения Jolt (несовпадение конфигурации, ошибки) — в stderr; без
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
        // Сработавшее утверждение Jolt (в Debug они включены) — в stderr.
        // true — остановиться на точке прерывания.
        bool AssertFailed(const char* expression, const char* message, const char* file,
                          JPH::uint line)
        {
            std::fprintf(stderr, "Jolt Physics: assertion '%s' failed at %s:%u%s%s\n",
                         expression, file, line,
                         message != nullptr ? ": " : "", message != nullptr ? message : "");
            return true;
        }
#endif
    }

    // Тела и ограничения одного экземпляра в Jolt. Заполняется в createInstanceBodies.
    struct JoltPhysicsBackend::InstanceRecord
    {
        RagdollHandle handle;
        std::vector<JPH::BodyID> bodies;                     // по индексу тела в профиле
        std::vector<JPH::Ref<JPH::Constraint>> constraints;
    };

    // Статическое тело окружения.
    struct JoltPhysicsBackend::StaticRecord
    {
        StaticBodyHandle handle;
        JPH::BodyID body;
    };

    JoltPhysicsBackend::JoltPhysicsBackend()
    {
        if (g_backendCount++ != 0)
            return;

        // Порядок обязателен: распределитель памяти — до любых вызовов Jolt,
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

        // Обратный порядок: снять регистрацию типов, затем уничтожить фабрику.
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }

    // Дальше — каркас: операции с физической системой не реализованы.

    bool JoltPhysicsBackend::create(const WorldParameters&)
    {
        return false;     // TODO(этап 3): PhysicsSystem, TempAllocator, JobSystemSingleThreaded.
    }

    void JoltPhysicsBackend::destroy()
    {
        // TODO(этап 3): освободить тела всех экземпляров, статические тела и систему.
    }

    bool JoltPhysicsBackend::isCreated() const
    {
        return false;
    }

    bool JoltPhysicsBackend::createInstanceBodies(RagdollHandle, const RagdollProfile&,
                                                  const SkeletonPose&, const RagdollInitialMotion&)
    {
        return false;     // TODO(этап 3): тела по позе; этап 4: ограничения JoltConstraintFactory.
    }

    void JoltPhysicsBackend::setInstanceStatic(RagdollHandle)
    {
        // TODO(этап 7): BodyInterface::SetMotionType в EMotionType::Static.
    }

    void JoltPhysicsBackend::removeInstanceBodies(RagdollHandle)
    {
        // TODO(этап 3): удалить ограничения и тела экземпляра.
    }

    bool JoltPhysicsBackend::addStaticPlane(StaticBodyHandle, const osg::Vec3d&, const osg::Vec3d&)
    {
        return false;     // TODO(этап 5)
    }

    bool JoltPhysicsBackend::addStaticBox(StaticBodyHandle, const osg::Vec3d&,
                                          const osg::Quatd&, const osg::Vec3d&)
    {
        return false;     // TODO(этап 5)
    }

    bool JoltPhysicsBackend::addStaticSphere(StaticBodyHandle, const osg::Vec3d&, double)
    {
        return false;     // TODO(этап 5)
    }

    bool JoltPhysicsBackend::addStaticCapsule(StaticBodyHandle, const osg::Vec3d&,
                                              const osg::Quatd&, double, double)
    {
        return false;     // TODO(этап 5)
    }

    void JoltPhysicsBackend::removeStaticBody(StaticBodyHandle)
    {
        // TODO(этап 5)
    }

    void JoltPhysicsBackend::applyForce(RagdollHandle, RagdollBodyId, const osg::Vec3d&)
    {
        // TODO(этап 6)
    }

    void JoltPhysicsBackend::applyForceAt(RagdollHandle, RagdollBodyId, const osg::Vec3d&,
                                          const osg::Vec3d&)
    {
        // TODO(этап 6)
    }

    void JoltPhysicsBackend::applyTorque(RagdollHandle, RagdollBodyId, const osg::Vec3d&)
    {
        // TODO(этап 6)
    }

    void JoltPhysicsBackend::applyImpulse(RagdollHandle, RagdollBodyId, const osg::Vec3d&)
    {
        // TODO(этап 6)
    }

    void JoltPhysicsBackend::applyImpulseAt(RagdollHandle, RagdollBodyId, const osg::Vec3d&,
                                            const osg::Vec3d&)
    {
        // TODO(этап 6)
    }

    void JoltPhysicsBackend::applyAngularImpulse(RagdollHandle, RagdollBodyId, const osg::Vec3d&)
    {
        // TODO(этап 6)
    }

    bool JoltPhysicsBackend::step(double, int)
    {
        return false;     // TODO(этап 3): PhysicsSystem::Update с аккумулятором менеджера.
    }

    void JoltPhysicsBackend::readInstancePose(RagdollHandle, SkeletonPose& pose) const
    {
        pose.clear();     // TODO(этап 3): преобразования тел через joltMath.h.
    }
} // namespace ragdoll
