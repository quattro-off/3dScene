#pragma once

// Контроллеры персонажа (Classes § 5.1): способ управления отделён от типа Character
// и заменяется без его пересоздания. Контроллер получает подшаг и заполняет команду
// кадра (CharacterCommand); выполняет её World через привязку персонажа. Для каждого
// обновления определён активный источник: у одиночного контроллера это он сам,
// HybridController выбирает активный источник по приоритету.
//
// Ввод устройств контроллер не читает: приложение записывает его в PlayerController.
// Состояние, нужное для Resume (Engine_Logic § 7.2), сохраняется через saveState().

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include <osg/Vec3d>

#include "wosTypes.h"

namespace wos
{
    class Character;

    class IController
    {
    public:
        virtual ~IController() = default;

        virtual ControllerKind kind() const = 0;

        // Активен ли источник управления в этом подшаге — спрашивается у источников
        // HybridController.
        virtual bool active() const { return true; }

        // Один подшаг deltaTime секунд: заполняет command. Состояние персонажа
        // контроллер не меняет.
        virtual void update(Character& character, double deltaTime, CharacterCommand& command) = 0;

        virtual void saveState(ControllerState& out) const { out = ControllerState{}; }
        virtual void restoreState(const ControllerState& in) { (void)in; }
    };

    // Ввод игрока на подшаг: приложение читает клавиатуру и мышь и записывает его в
    // PlayerController::setInput(). Движение удерживается до следующего setInput(),
    // поворот головы (lookYaw/lookPitch) потребляется одним подшагом.
    struct PlayerInputFrame
    {
        bool moveForward = false;
        bool moveBack = false;
        bool moveLeft = false;
        bool moveRight = false;
        Gait gait = Gait::Walk;
        Posture posture = Posture::Stand;
        double lookYaw = 0.0;                 // рад, вправо за подшаг
        double lookPitch = 0.0;               // рад, вверх за подшаг
    };

    // Без контроллера (ControllerKind::None): персонаж стоит (Classes § 5.3).
    class IdleController final : public IController
    {
    public:
        ControllerKind kind() const override { return ControllerKind::None; }
        void update(Character&, double, CharacterCommand& command) override { command = CharacterCommand{}; }
    };

    // Ввод игрока (Classes § 5.1). Направление движения — относительно взгляда
    // (heading): W и S — от игрока и к нему, A и D — влево и вправо.
    class PlayerController final : public IController
    {
    public:
        PlayerController() = default;
        explicit PlayerController(double heading) : heading_(wrap(heading)) {}

        ControllerKind kind() const override { return ControllerKind::Player; }

        void setInput(const PlayerInputFrame& input) { input_ = input; }
        const PlayerInputFrame& input() const { return input_; }

        // Участвует ли игрок в выборе источника HybridController (по умолчанию да).
        void setActive(bool active) { active_ = active; }
        bool active() const override { return active_; }

        // Азимут взгляда, рад: 0 — вдоль +X, положительный — вправо; в пределах (-180°, 180°].
        double heading() const { return heading_; }
        void setHeading(double heading) { heading_ = wrap(heading); }

        void update(Character&, double deltaTime, CharacterCommand& command) override;
        void saveState(ControllerState& out) const override;
        void restoreState(const ControllerState& in) override;

    private:
        static double wrap(double angle);

        PlayerInputFrame input_;
        double heading_ = 0.0;
        bool active_ = true;
    };

    // Сценарное управление (Classes § 5.1): ключи «время → команда» от начала
    // сценария; действует ключ с наибольшим временем не больше текущего, до первого
    // ключа персонаж стоит. Когда время превысило последний ключ, источник перестаёт
    // быть активным (гибрид может передать управление другому), а команда последнего
    // ключа продолжает выдаваться.
    class ScriptController final : public IController
    {
    public:
        struct Key
        {
            double time = 0.0;                 // с, от начала сценария
            CharacterCommand command;
        };

        void setScript(std::vector<Key> keys);  // сортирует по времени
        const std::vector<Key>& script() const { return keys_; }
        void restart() { time_ = 0.0; }

        double time() const { return time_; }
        double duration() const { return keys_.empty() ? 0.0 : keys_.back().time; }

        ControllerKind kind() const override { return ControllerKind::Script; }
        bool active() const override { return !keys_.empty() && time_ <= duration(); }
        void update(Character&, double deltaTime, CharacterCommand& command) override;
        void saveState(ControllerState& out) const override;
        void restoreState(const ControllerState& in) override;

    private:
        std::vector<Key> keys_;
        double time_ = 0.0;
    };

    // Логика AI (Classes § 5.1). Полноценной AI-системы в версии 0.1 нет (Classes § 13):
    // контроллер — обёртка над «мозгом», который задаёт приложение; без мозга источник
    // не активен и в списке доступных контроллеров не показывается.
    class AIController final : public IController
    {
    public:
        using Brain = std::function<void(Character& character, double deltaTime, CharacterCommand& command)>;

        void setBrain(Brain brain) { brain_ = std::move(brain); }

        ControllerKind kind() const override { return ControllerKind::AI; }
        bool active() const override { return brain_ != nullptr; }
        void update(Character& character, double deltaTime, CharacterCommand& command) override;

    private:
        Brain brain_;
    };

    // Комбинация источников с приоритетом (Classes § 5.1): из активных источников
    // обновляется один — с наибольшим приоритетом, при равенстве добавленный раньше.
    // Остальные источники в этом подшаге не обновляются.
    class HybridController final : public IController
    {
    public:
        void addSource(std::unique_ptr<IController> controller, int priority = 0);
        size_t sourceCount() const { return sources_.size(); }
        IController* source(size_t index);
        const IController* source(size_t index) const;

        // Источник, обновлявшийся в последнем подшаге; nullptr — активных не было.
        IController* activeSource() const { return activeSource_; }

        ControllerKind kind() const override { return ControllerKind::Hybrid; }
        bool active() const override;
        void update(Character& character, double deltaTime, CharacterCommand& command) override;
        void saveState(ControllerState& out) const override;
        void restoreState(const ControllerState& in) override;

    private:
        struct Source
        {
            std::unique_ptr<IController> controller;
            int priority = 0;
        };

        std::vector<Source> sources_;
        IController* activeSource_ = nullptr;
    };

    // Пустой контроллер заданного способа управления — для восстановления состояния
    // из Scene File: источники Hybrid и мозг AI приложение задаёт само.
    std::unique_ptr<IController> createController(ControllerKind kind);
} // namespace wos
