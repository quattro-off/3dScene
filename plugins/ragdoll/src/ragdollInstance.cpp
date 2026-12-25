#include "ragdoll/ragdollInstance.h"

#include "physics/joltPhysicsBackend.h"
#include "ragdoll/poseConverter.h"
#include "ragdoll/skeletonAdapter.h"

namespace ragdoll
{
    RagdollInstance::RagdollInstance(RagdollHandle handle, const RagdollProfile& profile,
                                     SkeletonAdapter& skeleton, JoltPhysicsBackend& backend)
        : handle_(handle)
        , profile_(profile)
        , skeleton_(skeleton)
        , backend_(backend)
    {
        // Преобразования тел — по числу тел профиля; до активации не используются.
        previous_.resize(profile_.bodies.size());
        current_.resize(profile_.bodies.size());
        quietStart_ = current_;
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

    bool RagdollInstance::activate(const RagdollInitialMotion* motion)
    {
        error_.clear();
        if (state_ != InstanceState::Inactive)
        {
            error_ = "the instance is not Inactive";
            return false;
        }

        // Поза и скорости на момент переключения (§ 16.2): поза — текущая поза скелета,
        // скорости — от приложения, из отсчётов адаптера либо нулевые.
        current_ = skeleton_.readPose();
        if (current_.size() != profile_.bodies.size())
        {
            error_ = "the profile is not bound to the skeleton";
            return false;
        }

        RagdollInitialMotion initial;
        if (motion != nullptr)
            initial = *motion;
        else if (!skeleton_.readMotion(initial))
            initial = {};

        if (!backend_.createInstanceBodies(handle_, profile_, current_, initial, error_))
            return false;

        // t0 = t1: отображаемая поза в кадре активации совпадает с позой источника (§ 10.6).
        previous_ = current_;
        skeleton_.invalidatePoseCache();    // отсчёты источника позы израсходованы
        activeTime_ = 0.0;
        forced_ = false;
        restartQuietWindow();
        state_ = InstanceState::Active;
        return true;
    }

    const std::string& RagdollInstance::lastError() const
    {
        return error_;
    }

    bool RagdollInstance::applyForce(RagdollBodyId body, const osg::Vec3d& force)
    {
        if (state_ != InstanceState::Active || body >= profile_.bodies.size()) return false;
        backend_.applyForce(handle_, body, force);
        return true;
    }

    bool RagdollInstance::applyForceAt(RagdollBodyId body, const osg::Vec3d& force,
                                       const osg::Vec3d& worldPoint)
    {
        if (state_ != InstanceState::Active || body >= profile_.bodies.size()) return false;
        backend_.applyForceAt(handle_, body, force, worldPoint);
        return true;
    }

    bool RagdollInstance::applyTorque(RagdollBodyId body, const osg::Vec3d& torque)
    {
        if (state_ != InstanceState::Active || body >= profile_.bodies.size()) return false;
        backend_.applyTorque(handle_, body, torque);
        return true;
    }

    bool RagdollInstance::applyImpulse(RagdollBodyId body, const osg::Vec3d& impulse)
    {
        if (state_ != InstanceState::Active || body >= profile_.bodies.size()) return false;
        backend_.applyImpulse(handle_, body, impulse);
        return true;
    }

    bool RagdollInstance::applyImpulseAt(RagdollBodyId body, const osg::Vec3d& impulse,
                                         const osg::Vec3d& worldPoint)
    {
        if (state_ != InstanceState::Active || body >= profile_.bodies.size()) return false;
        backend_.applyImpulseAt(handle_, body, impulse, worldPoint);
        return true;
    }

    bool RagdollInstance::applyAngularImpulse(RagdollBodyId body, const osg::Vec3d& impulse)
    {
        if (state_ != InstanceState::Active || body >= profile_.bodies.size()) return false;
        backend_.applyAngularImpulse(handle_, body, impulse);
        return true;
    }

    void RagdollInstance::endStep(double deltaTime)
    {
        if (state_ != InstanceState::Active) return;

        previous_ = current_;
        backend_.readInstancePose(handle_, current_);
        backend_.readInstanceMotion(handle_, motion_);
        backend_.readInstanceCentersOfMass(handle_, centersOfMass_);
        activeTime_ += deltaTime;

        if (StabilizationManager::isForced(profile_.world.stabilization, activeTime_, centersOfMass_))
        {
            stabilize(true);
            return;
        }

        // Условия покоя (§ 15.2) должны выполняться непрерывно в течение времени
        // подтверждения: скорости проверяются на каждом шаге, перемещение и события
        // контактов — за всё окно.
        const StabilizationSettings& settings = profile_.world.stabilization;
        if (!StabilizationManager::isQuiet(settings, motion_))
        {
            restartQuietWindow();
            return;
        }

        quietTime_ += deltaTime;
        if (quietTime_ + 1.0e-9 < settings.confirmationTime) return;

        const uint64_t contacts = backend_.instanceContactEvents(handle_);
        if (StabilizationManager::isMotionless(settings, quietStart_, current_) &&
            contacts == quietStartContacts_)
        {
            stabilize(false);
            return;
        }
        restartQuietWindow();
    }

    void RagdollInstance::stabilize(bool forced)
    {
        if (state_ != InstanceState::Active) return;

        backend_.setInstanceStatic(handle_);
        previous_ = current_;

        // Итоговая поза — последнее состояние физики без интерполяции; записывается
        // однократно, после чего кэш адаптера сбрасывается (§ 15.3).
        skeleton_.writePose(current_);
        skeleton_.invalidatePoseCache();
        forced_ = forced;
        state_ = InstanceState::Stable;
    }

    bool RagdollInstance::stabilizationWasForced() const
    {
        return forced_;
    }

    void RagdollInstance::markPendingRemoval()
    {
        if (state_ == InstanceState::PendingRemoval) return;
        backend_.removeInstanceBodies(handle_);
        state_ = InstanceState::PendingRemoval;
    }

    void RagdollInstance::writePose(double alpha)
    {
        if (state_ != InstanceState::Active) return;

        // Положение --- линейно, ориентация --- сферически (slerp); буфер переиспользуется.
        displayed_.resize(previous_.size());
        for (size_t i = 0; i < displayed_.size(); ++i)
            displayed_[i] = PoseConverter::interpolate(previous_[i], current_[i], alpha);
        skeleton_.writePose(displayed_);
    }

    void RagdollInstance::restartQuietWindow()
    {
        quietTime_ = 0.0;
        quietStart_ = current_;
        quietStartContacts_ = backend_.instanceContactEvents(handle_);
    }
} // namespace ragdoll
