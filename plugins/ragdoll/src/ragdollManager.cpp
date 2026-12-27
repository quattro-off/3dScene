#include "ragdoll/ragdollManager.h"

#include <algorithm>
#include <cmath>

#include "physics/joltPhysicsBackend.h"
#include "ragdoll/ragdollInstance.h"
#include "ragdoll/skeletonAdapter.h"

namespace ragdoll
{
    namespace
    {
        // Причина, по которой статический примитив не создан.
        const char* const cStaticFailed = ": the body cannot be created (invalid parameters or the physics world is full)";
    }

    RagdollManager::RagdollManager()
        : backend_(std::make_unique<JoltPhysicsBackend>())
    {
        // Backend создаётся вместе с менеджером: типы Jolt регистрируются при
        // создании первого backend в процессе и снимаются после уничтожения последнего.
        std::string error;
        if (!backend_->create(JoltPhysicsBackend::WorldParameters{}, error))
            lastError_ = "RagdollManager: " + error;
    }

    RagdollManager::~RagdollManager()
    {
        clear();
    }

    RagdollInstance* RagdollManager::find(RagdollHandle handle) const
    {
        if (!handle.isValid() || handle.index >= slots_.size()) return nullptr;
        const Slot& slot = slots_[handle.index];
        if (slot.instance == nullptr || slot.generation != handle.generation) return nullptr;
        return slot.instance.get();
    }

    RagdollHandle RagdollManager::create(const RagdollProfile& profile, SkeletonAdapter& skeleton)
    {
        lastError_.clear();
        if (!backend_->isCreated())
        {
            lastError_ = "RagdollManager::create: the physics world is not created";
            return RagdollHandle::invalid();
        }
        if (profile.bodies.empty() || profile.joints.size() + 1 != profile.bodies.size())
        {
            lastError_ = "RagdollManager::create: the profile must be a tree of bodies connected by joints";
            return RagdollHandle::invalid();
        }

        // Позу скелета пишет либо источник позы, либо Ragdoll (§ 16.4): второй экземпляр
        // для того же скелета не создаётся, пока первый не уничтожен.
        for (const Slot& slot : slots_)
        {
            if (slot.instance != nullptr && &slot.instance->skeleton() == &skeleton)
            {
                lastError_ = "RagdollManager::create: the skeleton already has a ragdoll instance; destroy it first";
                return RagdollHandle::invalid();
            }
        }

        // Профиль проверяется против скелета адаптера.
        std::string error;
        if (!skeleton.setProfile(profile, error))
        {
            lastError_ = "RagdollManager::create: " + error;
            return RagdollHandle::invalid();
        }

        // Мир физики один на менеджер: гравитация — из профиля первого экземпляра.
        const bool first = std::all_of(slots_.begin(), slots_.end(),
                                       [](const Slot& slot) { return slot.instance == nullptr; });

        size_t index = slots_.size();
        if (!freeSlots_.empty())
        {
            index = freeSlots_.back();
            freeSlots_.pop_back();
        }
        else
        {
            slots_.emplace_back();
        }

        if (first) backend_->setGravity(profile.world.gravity);

        Slot& slot = slots_[index];
        slot.instance = std::make_unique<RagdollInstance>(RagdollHandle{uint32_t(index), slot.generation},
                                                          profile, skeleton, *backend_);
        return slot.instance->handle();
    }

    void RagdollManager::erase(size_t index)
    {
        Slot& slot = slots_[index];
        if (slot.instance == nullptr) return;

        // Отсчёты позы, сделанные до активации, не должны попасть в скорости нового экземпляра.
        slot.instance->skeleton().invalidatePoseCache();
        slot.instance.reset();
        ++slot.generation;
        freeSlots_.push_back(index);
    }

    void RagdollManager::finishPendingRemovals()
    {
        for (size_t index = 0; index < slots_.size(); ++index)
        {
            const Slot& slot = slots_[index];
            if (slot.instance != nullptr && slot.instance->state() == InstanceState::PendingRemoval)
                erase(index);
        }
    }

    void RagdollManager::destroy(RagdollHandle handle)
    {
        RagdollInstance* instance = find(handle);
        if (instance == nullptr || instance->state() == InstanceState::PendingRemoval) return;

        instance->markPendingRemoval();
        // Вне update() удаление завершается сразу; внутри — в конце этого update().
        if (!updating_) erase(handle.index);
    }

    void RagdollManager::destroyAllFor(SkeletonAdapter& skeleton)
    {
        for (size_t index = 0; index < slots_.size(); ++index)
        {
            const Slot& slot = slots_[index];
            if (slot.instance != nullptr && &slot.instance->skeleton() == &skeleton)
                destroy(RagdollHandle{uint32_t(index), slot.generation});
        }
    }

    RagdollInstance* RagdollManager::get(RagdollHandle handle)
    {
        return find(handle);
    }

    size_t RagdollManager::instanceCount() const
    {
        size_t count = 0;
        for (const Slot& slot : slots_)
            count += slot.instance != nullptr && slot.instance->state() != InstanceState::PendingRemoval ? 1 : 0;
        return count;
    }

    const RagdollManager::Slot* RagdollManager::slotAt(size_t index) const
    {
        size_t seen = 0;
        for (const Slot& slot : slots_)
        {
            if (slot.instance == nullptr || slot.instance->state() == InstanceState::PendingRemoval)
                continue;
            if (seen == index) return &slot;
            ++seen;
        }
        return nullptr;
    }

    RagdollInstance* RagdollManager::instanceAt(size_t index)
    {
        const Slot* slot = slotAt(index);
        return slot != nullptr ? slot->instance.get() : nullptr;
    }

    const RagdollInstance* RagdollManager::instanceAt(size_t index) const
    {
        const Slot* slot = slotAt(index);
        return slot != nullptr ? slot->instance.get() : nullptr;
    }

    bool RagdollManager::activate(RagdollHandle handle, const RagdollInitialMotion* motion)
    {
        lastError_.clear();
        RagdollInstance* instance = find(handle);
        if (instance == nullptr)
        {
            lastError_ = "RagdollManager::activate: invalid or outdated handle";
            return false;
        }
        if (!instance->activate(motion))
        {
            lastError_ = "RagdollManager::activate: " + instance->lastError();
            return false;
        }
        return true;
    }

    void RagdollManager::update(double deltaTime)
    {
        // Отрицательное или нечисловое время кадра приравнивается к нулю (§ 14.1).
        accumulator_ += std::isfinite(deltaTime) && deltaTime > 0.0 ? deltaTime : 0.0;

        active_.clear();
        for (Slot& slot : slots_)
            if (slot.instance != nullptr && slot.instance->state() == InstanceState::Active)
                active_.push_back(slot.instance.get());

        if (active_.empty())
        {
            // Время не копится, пока физика не идёт.
            accumulator_ = 0.0;
            finishPendingRemovals();
            return;
        }

        // Шаг и подшаги — из профиля; физический шаг один для всей сцены.
        const WorldSettings& world = active_[0]->profile().world;
        const double step = world.fixedTimestep > 0.0 ? world.fixedTimestep : 1.0 / 60.0;
        const int maxSteps = std::max(world.maxStepsPerFrame, 1);

        updating_ = true;
        int steps = 0;
        while (accumulator_ >= step && steps < maxSteps)
        {
            // Неполный шаг (переполнились буферы контактов) тоже продвинул тела:
            // часть контактов движок проигнорировал.
            if (!backend_->step(step, world.substeps))
                lastError_ = "RagdollManager::update: the physics step ran out of contact buffers; some contacts were ignored";
            ++statistics_.stepCount;

            for (RagdollInstance* instance : active_)
            {
                instance->endStep(step);
                // endStep() переводит экземпляр в Stable не более одного раза.
                if (instance->state() == InstanceState::Stable && instance->stabilizationWasForced())
                    ++statistics_.stableForcedCount;
            }
            accumulator_ -= step;
            ++steps;
        }
        updating_ = false;

        // Шаги исчерпаны, а время осталось: остаток отбрасывается, а не навёрстывается.
        if (accumulator_ >= step) accumulator_ = 0.0;

        statistics_.lastStepSeconds = backend_->lastStepSeconds();
        statistics_.contactAdded = backend_->lastStepContactsAdded();
        statistics_.contactRemoved = backend_->lastStepContactsRemoved();

        finishPendingRemovals();

        // Отображаемая поза — между предыдущим и текущим шагами физики (§ 10.6);
        // Stable-экземпляры записывают позу однократно при переходе.
        const double alpha = std::clamp(accumulator_ / step, 0.0, 1.0);
        for (RagdollInstance* instance : active_)
            instance->writePose(alpha);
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

    StaticBodyHandle RagdollManager::addStaticPlane(const osg::Vec3d& normal, const osg::Vec3d& point)
    {
        lastError_.clear();
        const StaticBodyHandle handle = backend_->addStaticPlane(normal, point);
        if (!handle.isValid()) lastError_ = std::string("RagdollManager::addStaticPlane") + cStaticFailed;
        return handle;
    }

    StaticBodyHandle RagdollManager::addStaticBox(const osg::Vec3d& center, const osg::Quatd& rotation,
                                                  const osg::Vec3d& halfExtents)
    {
        lastError_.clear();
        const StaticBodyHandle handle = backend_->addStaticBox(center, rotation, halfExtents);
        if (!handle.isValid()) lastError_ = std::string("RagdollManager::addStaticBox") + cStaticFailed;
        return handle;
    }

    StaticBodyHandle RagdollManager::addStaticSphere(const osg::Vec3d& center, double radius)
    {
        lastError_.clear();
        const StaticBodyHandle handle = backend_->addStaticSphere(center, radius);
        if (!handle.isValid()) lastError_ = std::string("RagdollManager::addStaticSphere") + cStaticFailed;
        return handle;
    }

    StaticBodyHandle RagdollManager::addStaticCapsule(const osg::Vec3d& center, const osg::Quatd& rotation,
                                                      double halfHeight, double radius)
    {
        lastError_.clear();
        const StaticBodyHandle handle = backend_->addStaticCapsule(center, rotation, halfHeight, radius);
        if (!handle.isValid()) lastError_ = std::string("RagdollManager::addStaticCapsule") + cStaticFailed;
        return handle;
    }

    void RagdollManager::removeStaticBody(StaticBodyHandle handle)
    {
        backend_->removeStaticBody(handle);
    }

    size_t RagdollManager::inactiveCount() const
    {
        return countInState(InstanceState::Inactive);
    }

    size_t RagdollManager::activeCount() const
    {
        return countInState(InstanceState::Active);
    }

    size_t RagdollManager::stableCount() const
    {
        return countInState(InstanceState::Stable);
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
        data = {};

        SkeletonPose pose;
        for (const Slot& slot : slots_)
        {
            const RagdollInstance* instance = slot.instance.get();
            if (instance == nullptr) continue;

            // Тела — текущие (не интерполированные) рамки; пока экземпляр Inactive, тел нет.
            const RagdollHandle handle = instance->handle();
            backend_->readInstancePose(handle, pose);
            for (size_t body = 0; body < pose.size(); ++body)
                data.bodies.push_back(DebugBody{handle, RagdollBodyId(body), instance->state(), pose[body]});

            // Суставная точка — начало рамки дочернего тела; ориентация — рамка дочернего тела.
            const RagdollProfile& profile = instance->profile();
            for (const JointSettings& joint : profile.joints)
            {
                const size_t child = profile.bodyIndex(joint.child);
                if (child < pose.size()) data.joints.push_back(pose[child]);
            }
        }

        backend_->readContactPoints(data.contactPoints, data.contactNormals);
    }

    void RagdollManager::clear()
    {
        for (size_t index = 0; index < slots_.size(); ++index)
        {
            Slot& slot = slots_[index];
            if (slot.instance == nullptr) continue;
            slot.instance->markPendingRemoval();
            erase(index);
        }
        backend_->removeAllStaticBodies();
        statistics_ = {};
        accumulator_ = 0.0;
    }

    size_t RagdollManager::countInState(InstanceState state) const
    {
        size_t count = 0;
        for (const Slot& slot : slots_)
            count += slot.instance != nullptr && slot.instance->state() == state ? 1 : 0;
        return count;
    }
} // namespace ragdoll
