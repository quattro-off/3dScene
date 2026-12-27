#include "joltPhysicsBackend.h"

namespace ragdoll
{
    bool JoltWorldBuilder::setup(JPH::PhysicsSystem& physicsSystem,
                                 const JoltPhysicsBackend::CollisionLayers& layers,
                                 const JoltPhysicsBackend::WorldParameters& parameters,
                                 std::string& error)
    {
        // Границы мира. Число тел складывается из подвижных и неподвижных; идентификатор
        // тела в Jolt ограничен.
        if (parameters.maxRigidBodies <= 0 || parameters.maxStaticBodies < 0 ||
            parameters.maxBodyPairs <= 0 || parameters.maxContactConstraints <= 0)
        {
            error = "JoltWorldBuilder::setup: world limits must be positive";
            return false;
        }
        if (parameters.velocityIterations <= 0 || parameters.positionIterations <= 0)
        {
            error = "JoltWorldBuilder::setup: the number of solver iterations must be positive";
            return false;
        }
        const uint64_t bodies = uint64_t(parameters.maxRigidBodies) + uint64_t(parameters.maxStaticBodies);
        if (bodies > uint64_t(JPH::BodyID::cMaxBodyIndex) + 1u)
        {
            error = "JoltWorldBuilder::setup: the number of bodies exceeds the limit of Jolt";
            return false;
        }

        // Мьютексы тел --- 0: Jolt выбирает их число сам. Слои столкновений (§ 13.2) ---
        // таблицы объекта CollisionLayers; интерфейсы живут дольше системы.
        physicsSystem.Init(JPH::uint(bodies), 0, JPH::uint(parameters.maxBodyPairs),
                           JPH::uint(parameters.maxContactConstraints), layers.broadPhase,
                           layers.objectVsBroadPhase, layers.objectVsObject);

        // Параметры устойчивости решателя (ТЗ § 4.1): итерации за подшаг, остальные
        // настройки движка --- по умолчанию.
        JPH::PhysicsSettings settings = physicsSystem.GetPhysicsSettings();
        settings.mNumVelocitySteps = JPH::uint(parameters.velocityIterations);
        settings.mNumPositionSteps = JPH::uint(parameters.positionIterations);
        physicsSystem.SetPhysicsSettings(settings);
        return true;
    }
} // namespace ragdoll
