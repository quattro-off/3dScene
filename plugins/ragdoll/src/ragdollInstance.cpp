#include "ragdoll/ragdollInstance.h"

namespace ragdoll
{
    RagdollInstance::RagdollInstance(RagdollHandle handle, const RagdollProfile& profile,
                                     SkeletonAdapter& skeleton)
        : handle_(handle)
        , profile_(profile)
        , skeleton_(skeleton)
    {
        // TODO(этап 3): преобразования тел — по числу тел профиля.
    }

    RagdollInstance::~RagdollInstance() = default;

    RagdollHandle RagdollInstance::handle() const
    {
        return handle_;
    }

    InstanceState RagdollInstance::state() const
    {
        return state_;
    }

    const RagdollProfile& RagdollInstance::profile() const
    {
        return profile_;
    }

    SkeletonAdapter& RagdollInstance::skeleton() const
    {
        return skeleton_;
    }

    // Дальше — каркас: физических тел у экземпляра нет, переходы не выполняются.

    bool RagdollInstance::activate(const RagdollInitialMotion* /*motion*/)
    {
        return false;     // TODO(этап 3): поза адаптера, скорости, тела через backend;
                          // состояние Active.
    }

    bool RagdollInstance::applyForce(RagdollBodyId, const osg::Vec3d&)
    {
        return false;     // TODO(этап 6)
    }

    bool RagdollInstance::applyForceAt(RagdollBodyId, const osg::Vec3d&, const osg::Vec3d&)
    {
        return false;     // TODO(этап 6)
    }

    bool RagdollInstance::applyTorque(RagdollBodyId, const osg::Vec3d&)
    {
        return false;     // TODO(этап 6)
    }

    bool RagdollInstance::applyImpulse(RagdollBodyId, const osg::Vec3d&)
    {
        return false;     // TODO(этап 6)
    }

    bool RagdollInstance::applyImpulseAt(RagdollBodyId, const osg::Vec3d&, const osg::Vec3d&)
    {
        return false;     // TODO(этап 6)
    }

    bool RagdollInstance::applyAngularImpulse(RagdollBodyId, const osg::Vec3d&)
    {
        return false;     // TODO(этап 6)
    }

    void RagdollInstance::beginStep()
    {
        // TODO(этап 6): применить накопленные силы и импульсы.
    }

    void RagdollInstance::endStep()
    {
        // TODO(этап 7): критерии стабилизации; previous_ <- current_.
    }

    void RagdollInstance::stabilize(bool /*forced*/)
    {
        // TODO(этап 7): тела -> Static через backend, итоговая поза в Skeleton
        // без интерполяции, состояние Stable.
    }

    void RagdollInstance::markPendingRemoval()
    {
        state_ = InstanceState::PendingRemoval;
        // TODO(этап 3): освободить тела и ограничения через backend.
    }

    void RagdollInstance::writePose(double /*alpha*/) const
    {
        // TODO(этап 6): интерполированная поза — в Skeleton через адаптер.
    }
} // namespace ragdoll
