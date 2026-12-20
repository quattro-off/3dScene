#include "ragdoll/ragdollManager.h"

#include "physics/joltPhysicsBackend.h"

namespace ragdoll
{
    RagdollManager::RagdollManager()
        : backend_(std::make_unique<JoltPhysicsBackend>())
    {
        // Backend создаётся вместе с менеджером: типы Jolt регистрируются при
        // создании первого backend в процессе и снимаются после уничтожения последнего.
    }

    RagdollManager::~RagdollManager() = default;

    // Каркас: менеджер пуст. Экземпляры не создаются, физика не ведётся;
    // недействительные handle и нулевые счётчики — до этапов 3–7.

    RagdollInstance* RagdollManager::find(RagdollHandle /*handle*/) const
    {
        return nullptr;   // TODO(этап 3): слот handle.index и совпадение поколений.
    }

    RagdollHandle RagdollManager::create(const RagdollProfile& /*profile*/, SkeletonAdapter& /*skeleton*/)
    {
        // TODO(этап 3): проверить профиль против скелета, занять свободный слот,
        // создать экземпляр в состоянии Inactive.
        lastError_ = "RagdollManager::create: not implemented (stage 3)";
        return RagdollHandle::invalid();
    }

    void RagdollManager::destroy(RagdollHandle /*handle*/)
    {
        // TODO(этап 3): экземпляр -> PendingRemoval; удаление — в конце update().
    }

    void RagdollManager::destroyAllFor(SkeletonAdapter& /*skeleton*/)
    {
        // TODO(этап 3): destroy() для каждого экземпляра адаптера.
    }

    RagdollInstance* RagdollManager::get(RagdollHandle handle)
    {
        return find(handle);
    }

    void RagdollManager::update(double /*deltaTime*/)
    {
        // TODO(этап 3): аккумулятор времени, не более maxStepsPerFrame фиксированных
        // шагов за кадр (§ 14.1); этап 7: стабилизация; этап 6: запись поз.
    }

    bool RagdollManager::activate(RagdollHandle handle, const RagdollInitialMotion* motion)
    {
        RagdollInstance* instance = find(handle);
        return instance != nullptr && instance->activate(motion);
    }

    bool RagdollManager::applyForce(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& force)
    {
        RagdollInstance* instance = find(handle);
        return instance != nullptr && instance->applyForce(body, force);
    }

    bool RagdollManager::applyForceAt(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& force,
                                      const osg::Vec3d& worldPoint)
    {
        RagdollInstance* instance = find(handle);
        return instance != nullptr && instance->applyForceAt(body, force, worldPoint);
    }

    bool RagdollManager::applyTorque(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& torque)
    {
        RagdollInstance* instance = find(handle);
        return instance != nullptr && instance->applyTorque(body, torque);
    }

    bool RagdollManager::applyImpulse(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse)
    {
        RagdollInstance* instance = find(handle);
        return instance != nullptr && instance->applyImpulse(body, impulse);
    }

    bool RagdollManager::applyImpulseAt(RagdollHandle handle, RagdollBodyId body, const osg::Vec3d& impulse,
                                        const osg::Vec3d& worldPoint)
    {
        RagdollInstance* instance = find(handle);
        return instance != nullptr && instance->applyImpulseAt(body, impulse, worldPoint);
    }

    bool RagdollManager::applyAngularImpulse(RagdollHandle handle, RagdollBodyId body,
                                             const osg::Vec3d& impulse)
    {
        RagdollInstance* instance = find(handle);
        return instance != nullptr && instance->applyAngularImpulse(body, impulse);
    }

    StaticBodyHandle RagdollManager::addStaticPlane(const osg::Vec3d& /*normal*/, const osg::Vec3d& /*point*/)
    {
        return StaticBodyHandle::invalid();   // TODO(этап 5): backend_->addStaticPlane.
    }

    StaticBodyHandle RagdollManager::addStaticBox(const osg::Vec3d& /*center*/, const osg::Quatd& /*rotation*/,
                                                  const osg::Vec3d& /*halfExtents*/)
    {
        return StaticBodyHandle::invalid();   // TODO(этап 5)
    }

    StaticBodyHandle RagdollManager::addStaticSphere(const osg::Vec3d& /*center*/, double /*radius*/)
    {
        return StaticBodyHandle::invalid();   // TODO(этап 5)
    }

    StaticBodyHandle RagdollManager::addStaticCapsule(const osg::Vec3d& /*center*/, const osg::Quatd& /*rotation*/,
                                                      double /*halfHeight*/, double /*radius*/)
    {
        return StaticBodyHandle::invalid();   // TODO(этап 5)
    }

    void RagdollManager::removeStaticBody(StaticBodyHandle /*handle*/)
    {
        // TODO(этап 5)
    }

    size_t RagdollManager::inactiveCount() const
    {
        return 0;   // TODO(этап 3): экземпляры в состоянии Inactive.
    }

    size_t RagdollManager::activeCount() const
    {
        return 0;   // TODO(этап 3)
    }

    size_t RagdollManager::stableCount() const
    {
        return 0;   // TODO(этап 7)
    }

    const RagdollStatistics& RagdollManager::statistics() const
    {
        return statistics_;
    }

    const std::string& RagdollManager::lastError() const
    {
        return lastError_;
    }

    void RagdollManager::collectDebugData(RagdollDebugData& data) const
    {
        data = {};   // TODO(этап 6): тела, суставные точки и контакты (§ 17).
    }

    void RagdollManager::clear()
    {
        // TODO(этап 3): уничтожить все экземпляры и статические тела.
    }
} // namespace ragdoll
