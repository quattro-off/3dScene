#include "wos/Controller.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace wos
{
    namespace
    {
        // Приводит угол к диапазону (-180°, 180°]; угол уже в диапазоне возвращается
        // как есть — без потери точности.
        double wrapAngle(double angle)
        {
            constexpr double kTurn = 2.0 * std::numbers::pi;
            if (!std::isfinite(angle))
                return 0.0;
            if (angle > std::numbers::pi || angle <= -std::numbers::pi)
            {
                angle = std::fmod(angle, kTurn);
                if (angle > std::numbers::pi)
                    angle -= kTurn;
                else if (angle <= -std::numbers::pi)
                    angle += kTurn;
                // Ошибка округления на границе: -180° — это то же направление, что 180°.
                if (angle > std::numbers::pi || angle <= -std::numbers::pi)
                    angle = std::numbers::pi;
            }
            return angle;
        }
    }

    // --- PlayerController ---------------------------------------------------------

    double PlayerController::wrap(double angle)
    {
        return wrapAngle(angle);
    }

    void PlayerController::update(Character&, double, CharacterCommand& command)
    {
        // Поворот головы потребляется этим подшагом: следующий подшаг с тем же вводом
        // голову дальше не повернёт.
        heading_ = wrapAngle(heading_ + input_.lookYaw);

        // Оси взгляда в плоскости пола: вперёд и вправо. Угол 0 — вдоль +X,
        // положительный — к +Z (вправо).
        const double forwardX = std::cos(heading_);
        const double forwardZ = std::sin(heading_);
        const osg::Vec3d forward(forwardX, 0.0, forwardZ);
        const osg::Vec3d right(-forwardZ, 0.0, forwardX);

        osg::Vec3d direction;
        if (input_.moveForward)
            direction += forward;
        if (input_.moveBack)
            direction -= forward;
        if (input_.moveRight)
            direction += right;
        if (input_.moveLeft)
            direction -= right;
        if (direction.length2() > 0.0)
            direction.normalize();

        command = CharacterCommand{};
        command.moveDirection = direction;
        command.gait = input_.gait;
        command.posture = input_.posture;
        command.lookYaw = input_.lookYaw;
        command.lookPitch = input_.lookPitch;

        input_.lookYaw = 0.0;
        input_.lookPitch = 0.0;
    }

    void PlayerController::saveState(ControllerState& out) const
    {
        out = ControllerState{};
        out.heading = heading_;
    }

    void PlayerController::restoreState(const ControllerState& in)
    {
        heading_ = wrapAngle(in.heading);
    }

    // --- ScriptController -----------------------------------------------------------

    void ScriptController::setScript(std::vector<Key> keys)
    {
        keys_ = std::move(keys);
        std::stable_sort(keys_.begin(), keys_.end(),
                         [](const Key& a, const Key& b) { return a.time < b.time; });
    }

    void ScriptController::update(Character&, double deltaTime, CharacterCommand& command)
    {
        if (deltaTime > 0.0)
            time_ += deltaTime;

        command = CharacterCommand{};
        for (auto key = keys_.rbegin(); key != keys_.rend(); ++key)
        {
            if (key->time <= time_)
            {
                command = key->command;
                break;
            }
        }
    }

    void ScriptController::saveState(ControllerState& out) const
    {
        out = ControllerState{};
        out.time = time_;
    }

    void ScriptController::restoreState(const ControllerState& in)
    {
        time_ = in.time > 0.0 ? in.time : 0.0;
    }

    // --- AIController -------------------------------------------------------------

    void AIController::update(Character& character, double deltaTime, CharacterCommand& command)
    {
        command = CharacterCommand{};
        if (brain_)
            brain_(character, deltaTime, command);
    }

    // --- HybridController ---------------------------------------------------------

    void HybridController::addSource(std::unique_ptr<IController> controller, int priority)
    {
        if (controller != nullptr)
            sources_.push_back(Source{std::move(controller), priority});
    }

    IController* HybridController::source(size_t index)
    {
        return index < sources_.size() ? sources_[index].controller.get() : nullptr;
    }

    const IController* HybridController::source(size_t index) const
    {
        return index < sources_.size() ? sources_[index].controller.get() : nullptr;
    }

    bool HybridController::active() const
    {
        for (const Source& source : sources_)
        {
            if (source.controller != nullptr && source.controller->active())
                return true;
        }
        return false;
    }

    void HybridController::update(Character& character, double deltaTime, CharacterCommand& command)
    {
        activeSource_ = nullptr;
        int bestPriority = 0;
        for (Source& source : sources_)
        {
            if (source.controller == nullptr || !source.controller->active())
                continue;
            if (activeSource_ == nullptr || source.priority > bestPriority)
            {
                activeSource_ = source.controller.get();
                bestPriority = source.priority;
            }
        }

        command = CharacterCommand{};
        if (activeSource_ != nullptr)
            activeSource_->update(character, deltaTime, command);
    }

    void HybridController::saveState(ControllerState& out) const
    {
        out = ControllerState{};
        if (activeSource_ != nullptr)
            activeSource_->saveState(out);
    }

    void HybridController::restoreState(const ControllerState& in)
    {
        // Каждый источник берёт из состояния своё поле: игрок — азимут, сценарий — время.
        for (Source& source : sources_)
        {
            if (source.controller != nullptr)
                source.controller->restoreState(in);
        }
    }

    std::unique_ptr<IController> createController(ControllerKind kind)
    {
        switch (kind)
        {
        case ControllerKind::Player:
            return std::make_unique<PlayerController>();
        case ControllerKind::Script:
            return std::make_unique<ScriptController>();
        case ControllerKind::Hybrid:
            return std::make_unique<HybridController>();
        case ControllerKind::AI:
            return std::make_unique<AIController>();
        case ControllerKind::None:
            break;
        }
        return std::make_unique<IdleController>();
    }
} // namespace wos
