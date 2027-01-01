#include "wos/World.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "wos/ObjectFactory.h"
#include "wos/WorldObject.h"

namespace wos
{
    namespace
    {
        // Допуск сравнения накопленного времени с шагом: 1/60 с, набранная из
        // дробных слагаемых, отличается от шага на единицы последнего разряда.
        constexpr double kTimeEpsilon = 1e-12;

        Error wrongMode(const char* operation, SceneMode mode)
        {
            return Error(ErrorCode::WrongMode,
                         std::string(operation) + ": в режиме " + toString(mode)
                             + " редактирование запрещено — перейдите в Pause или Edit (Engine_Logic § 2)");
        }

        Error notFound(const char* operation, ObjectID id)
        {
            return Error(ErrorCode::NotFound, std::string(operation) + ": объект не найден", id);
        }

        std::string idText(ObjectID id)
        {
            return std::to_string(id.value);
        }
    }

    World::World() = default;
    World::~World() = default;

    // --- Служебное -----------------------------------------------------------------------

    std::expected<void, Error> World::requireEdit(const char* operation) const
    {
        if (mode_ == SceneMode::Simulation)
            return std::unexpected(wrongMode(operation, mode_));
        return {};
    }

    void World::recordError(const Error& error)
    {
        lastError_ = error;
        if (diagnostic_)
            diagnostic_(error);
    }

    // --- Глобальные параметры --------------------------------------------------------------

    std::expected<void, Error> World::setFloorHeight(double height)
    {
        if (auto ok = requireEdit("setFloorHeight"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        if (!std::isfinite(height))
        {
            const Error error(ErrorCode::InvalidArgument, "floor_height: нечисловое значение");
            recordError(error);
            return std::unexpected(error);
        }
        floorHeight_ = height;
        dirty_ = true;
        return {};
    }

    // --- Режимы -----------------------------------------------------------------------------

    bool World::isDirty() const
    {
        if (dirty_)
            return true;
        if (!hasBaseline_)
            return false;
        // Результаты моделирования — тоже несохранённые изменения (Engine_Logic § 4 GUI).
        return capture() != baseline_;
    }

    std::expected<void, Error> World::play()
    {
        if (mode_ != SceneMode::Edit)
        {
            const Error error(ErrorCode::WrongMode, "play: запуск моделирования — только из Edit");
            recordError(error);
            return std::unexpected(error);
        }

        // Baseline — последнее успешно сохранённое состояние (Engine_Logic § 5, п. 4;
        // § 1): Stop возвращает мир к нему, а не к состоянию на момент Play. Пока сцена
        // не сохранялась и не загружалась, baseline — состояние на момент Play.
        // Несохранённые правки до Play будут потеряны при Stop — поэтому GUI предлагает
        // Save или Cancel до запуска (§ 5, п. 3; молчаливое сохранение запрещено).
        SceneState state = capture();
        for (const ObjectState& entry : state.objects)
        {
            std::string reason;
            if (!ObjectFactory::validate(entry, &reason))
            {
                const Error error(ErrorCode::InvalidArgument, "play: " + reason, entry.id, entry.resource);
                recordError(error);
                return std::unexpected(error);
            }
        }
        if (!hasBaseline_)
        {
            baseline_ = std::move(state);
            hasBaseline_ = true;
        }
        lifecycle_.cancelPending();
        damage_.clear();
        accumulator_ = 0.0;
        stepCount_ = 0;
        mode_ = SceneMode::Simulation;
        if (physics_ != nullptr)
            physics_->simulationStarted(*this);
        return {};
    }

    std::expected<void, Error> World::pause()
    {
        if (mode_ != SceneMode::Simulation)
        {
            const Error error(ErrorCode::WrongMode, "pause: приостановка — только из Simulation");
            recordError(error);
            return std::unexpected(error);
        }
        mode_ = SceneMode::Pause;
        if (physics_ != nullptr)
            physics_->simulationPaused();
        return {};
    }

    std::expected<void, Error> World::resume()
    {
        if (mode_ != SceneMode::Pause)
        {
            const Error error(ErrorCode::WrongMode, "resume: продолжение — только из Pause");
            recordError(error);
            return std::unexpected(error);
        }
        mode_ = SceneMode::Simulation;
        if (physics_ != nullptr)
            physics_->simulationStarted(*this);
        return {};
    }

    std::expected<void, Error> World::stop()
    {
        if (mode_ == SceneMode::Edit)
        {
            const Error error(ErrorCode::WrongMode, "stop: прекращение моделирования — из Simulation или Pause");
            recordError(error);
            return std::unexpected(error);
        }

        // 1–3. Новые события и отложенные операции текущего шага отменяются.
        damage_.clear();
        lifecycle_.cancelPending();
        accumulator_ = 0.0;

        // 4. Физические и игровые представления снимаются до восстановления.
        if (physics_ != nullptr)
            physics_->simulationStopped();

        // 5–10. Восстановление baseline: лишние объекты удаляются, недостающие
        // воссоздаются с прежними ObjectID, состояния и связи восстанавливаются.
        if (hasBaseline_)
        {
            if (auto restored = restoreInternal(baseline_); !restored)
            {
                recordError(restored.error());
                return std::unexpected(restored.error());
            }
        }

        mode_ = SceneMode::Edit;
        dirty_ = false;
        return {};
    }

    // --- Кадр -------------------------------------------------------------------------------

    std::expected<void, Error> World::setTiming(const Timing& timing)
    {
        if (auto ok = requireEdit("setTiming"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        if (!std::isfinite(timing.fixedTimestep) || !(timing.fixedTimestep > 0.0)
            || timing.maxSubsteps < 1 || !std::isfinite(timing.maxFrameTime) || !(timing.maxFrameTime > 0.0))
        {
            const Error error(ErrorCode::InvalidArgument,
                              "timing: fixedTimestep и maxFrameTime конечны и больше нуля, maxSubsteps >= 1");
            recordError(error);
            return std::unexpected(error);
        }
        timing_ = timing;
        return {};
    }

    void World::frame(double deltaTime)
    {
        // В Edit и Pause системы, меняющие мир, заморожены (Engine_Logic § 2).
        if (mode_ != SceneMode::Simulation)
            return;

        // Отрицательное и нечисловое значение приравнивается к нулю; шаг кадра
        // ограничивается сверху — долгая пауза не даёт всплеска подшагов.
        const double frameTime = deltaTime > 0.0 ? std::min(deltaTime, timing_.maxFrameTime) : 0.0;
        accumulator_ += frameTime;

        int steps = 0;
        while (accumulator_ + kTimeEpsilon >= timing_.fixedTimestep && steps < timing_.maxSubsteps)
        {
            accumulator_ -= timing_.fixedTimestep;
            stepOnce(timing_.fixedTimestep);
            ++steps;
            ++stepCount_;
        }

        // Лимит подшагов: время, не поместившееся в кадр, отбрасывается — иначе
        // отставание накапливалось бы от кадра к кадру.
        if (steps >= timing_.maxSubsteps && accumulator_ > 0.0)
            accumulator_ = 0.0;
        if (std::abs(accumulator_) < 1e-9)
            accumulator_ = 0.0;
    }

    void World::stepOnce(double deltaTime)
    {
        // 2–3. Контроллеры персонажей, AI и сценарная логика (Engine_Logic § 5.1).
        std::vector<Character*> characters;
        registry_.enumerate(characters);
        for (Character* character : characters)
        {
            if (!character->isAlive())
            {
                character->behaviour.state = BehaviourState::Dead;
                character->behaviour.command = CharacterCommand{};
                continue;
            }
            CharacterCommand command;
            character->controller().update(*character, deltaTime, command);
            character->behaviour.command = command;
            character->behaviour.state = command.moving() ? BehaviourState::Moving : BehaviourState::Idle;
        }

        // 4. Анимация как активный источник позы — привязка к Animation Plugin (шаг 2);
        //    одновременно с Ragdoll одна поза не пишется (Classes § 5.2).

        // 5–6. Фиксированный шаг физики и применение результатов к Transform.
        if (physics_ != nullptr)
            physics_->step(*this, deltaTime);

        // 7–8. Damage Events → DamageSystem; удаления — в безопасную очередь.
        damage_.process(registry_, [this](ObjectID id) { lifecycle_.queueDestroy(id); });
        for (Character* character : characters)
        {
            if (!character->isAlive())
            {
                character->behaviour.state = BehaviourState::Dead;
                character->behaviour.command = CharacterCommand{};
            }
        }

        // 9. Безопасная очередь создания/удаления объектов.
        ObjectLifecycle::Handlers handlers;
        handlers.destroy = [this](ObjectID id) { removeObject(id); };
        handlers.spawn = [this](ObjectState& state) { spawnNow(state); };
        lifecycle_.flush(handlers);
    }

    // --- Редактор ---------------------------------------------------------------------------

    std::expected<ObjectID, Error> World::publish(const ObjectState& state, std::optional<double> aboveFloor,
                                                  bool markDirty)
    {
        ObjectState description = state;
        if (aboveFloor.has_value())
            description.transform.position.y = floorHeight_ + *aboveFloor;

        // Некорректный объект не публикуется (Classes § 4.4): проверка — в фабрике.
        auto object = ObjectFactory::create(description);
        if (!object)
        {
            recordError(object.error());
            return std::unexpected(object.error());
        }

        const ObjectID id = ObjectID::of(nextId_++);
        if (auto added = registry_.add(std::move(*object), id); !added)
        {
            recordError(added.error());
            return std::unexpected(added.error());
        }

        if (physics_ != nullptr)
            physics_->objectAdded(*registry_.find(id));
        if (markDirty)
            dirty_ = true;
        return id;
    }

    void World::removeObject(ObjectID id)
    {
        // Снимаются регистрация, физическое тело и коллизия (Classes § 12.4).
        std::unique_ptr<WorldObject> object = registry_.remove(id);
        if (object == nullptr)
            return;
        if (physics_ != nullptr)
            physics_->objectRemoving(*object);
        object.reset();
    }

    void World::spawnNow(ObjectState& state)
    {
        if (auto id = publish(state, std::nullopt, false); !id)
            recordError(id.error());
    }

    std::expected<ObjectID, Error> World::create(const ObjectState& state, std::optional<double> aboveFloor)
    {
        if (auto ok = requireEdit("create"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        return publish(state, aboveFloor, true);
    }

    std::expected<void, Error> World::destroy(ObjectID id)
    {
        if (auto ok = requireEdit("destroy"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        if (!registry_.contains(id))
        {
            const Error error = notFound("destroy", id);
            recordError(error);
            return std::unexpected(error);
        }
        removeObject(id);
        dirty_ = true;
        return {};
    }

    std::expected<void, Error> World::rename(ObjectID id, const std::string& name)
    {
        if (auto ok = requireEdit("rename"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        WorldObject* object = registry_.find(id);
        if (object == nullptr)
        {
            const Error error = notFound("rename", id);
            recordError(error);
            return std::unexpected(error);
        }
        if (name.empty())
        {
            const Error error(ErrorCode::InvalidArgument, "rename: имя экземпляра не может быть пустым", id);
            recordError(error);
            return std::unexpected(error);
        }
        object->name_ = name;
        dirty_ = true;
        return {};
    }

    std::expected<void, Error> World::setTransform(ObjectID id, const Transform& transform)
    {
        if (auto ok = requireEdit("setTransform"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        WorldObject* object = registry_.find(id);
        if (object == nullptr)
        {
            const Error error = notFound("setTransform", id);
            recordError(error);
            return std::unexpected(error);
        }
        std::string reason;
        if (!transform.validate(&reason))
        {
            const Error error(ErrorCode::InvalidArgument, "setTransform: " + reason, id, object->resource());
            recordError(error);
            return std::unexpected(error);
        }
        object->transform_ = transform.normalized();
        dirty_ = true;
        if (physics_ != nullptr)
            physics_->objectModified(*object);
        return {};
    }

    std::expected<void, Error> World::setObjectState(ObjectID id, const ObjectState& state)
    {
        if (auto ok = requireEdit("setObjectState"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        WorldObject* object = registry_.find(id);
        if (object == nullptr)
        {
            const Error error = notFound("setObjectState", id);
            recordError(error);
            return std::unexpected(error);
        }
        ObjectState description = state;
        description.id = id;
        if (auto applied = ObjectFactory::apply(*object, description); !applied)
        {
            recordError(applied.error());
            return std::unexpected(applied.error());
        }
        dirty_ = true;
        if (physics_ != nullptr)
            physics_->objectModified(*object);
        return {};
    }

    std::expected<void, Error> World::notifyModified(ObjectID id)
    {
        if (auto ok = requireEdit("notifyModified"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        WorldObject* object = registry_.find(id);
        if (object == nullptr)
        {
            const Error error = notFound("notifyModified", id);
            recordError(error);
            return std::unexpected(error);
        }
        dirty_ = true;
        if (physics_ != nullptr)
            physics_->objectModified(*object);
        return {};
    }

    // --- Состояние --------------------------------------------------------------------------

    SceneState World::capture() const
    {
        SceneState state;
        state.floorHeight = floorHeight_;
        std::vector<WorldObject*> objects;
        registry_.enumerate(objects);
        state.objects.reserve(objects.size());
        for (const WorldObject* object : objects)
            state.objects.push_back(object->capture());
        return state;
    }

    std::expected<void, Error> World::restoreInternal(const SceneState& state)
    {
        // 1. Проверка всех описаний — до какого-либо изменения мира (Engine_Logic
        //    § 3: только после успешной проверки заменяется активный World).
        std::set<uint64_t> ids;
        for (const ObjectState& entry : state.objects)
        {
            std::string reason;
            if (!ObjectFactory::validate(entry, &reason))
            {
                const Error error(ErrorCode::InvalidArgument, "restore: " + reason, entry.id, entry.resource);
                recordError(error);
                return std::unexpected(error);
            }
            if (!ids.insert(entry.id.value).second)
            {
                const Error error(ErrorCode::InvalidArgument, "restore: повторяющийся id " + idText(entry.id), entry.id);
                recordError(error);
                return std::unexpected(error);
            }
            const WorldObject* existing = registry_.find(entry.id);
            if (existing != nullptr && existing->category() != entry.category)
            {
                const Error error(ErrorCode::InvalidArgument,
                                  "restore: объект " + idText(entry.id) + " — " + toString(existing->category())
                                      + ", в состоянии — " + toString(entry.category),
                                  entry.id);
                recordError(error);
                return std::unexpected(error);
            }
        }

        // 2. Объекты, созданные после снимка, удаляются (Engine_Logic § 8, п. 5).
        std::vector<WorldObject*> objects;
        registry_.enumerate(objects);
        for (const WorldObject* object : objects)
        {
            if (ids.find(object->id().value) == ids.end())
                removeObject(object->id());
        }

        // 3. Отсутствующие воссоздаются с прежними ObjectID (п. 6), остальные
        //    перезаписываются целиком (п. 7–8).
        for (const ObjectState& entry : state.objects)
        {
            WorldObject* existing = registry_.find(entry.id);
            if (existing != nullptr)
            {
                if (auto applied = ObjectFactory::apply(*existing, entry); !applied)
                {
                    recordError(applied.error());
                    return std::unexpected(applied.error());
                }
                if (physics_ != nullptr)
                    physics_->objectModified(*existing);
            }
            else
            {
                auto object = ObjectFactory::create(entry);
                if (!object)
                {
                    recordError(object.error());
                    return std::unexpected(object.error());
                }
                if (auto added = registry_.add(std::move(*object), entry.id); !added)
                {
                    recordError(added.error());
                    return std::unexpected(added.error());
                }
                if (physics_ != nullptr)
                    physics_->objectAdded(*registry_.find(entry.id));
            }
            nextId_ = std::max(nextId_, entry.id.value + 1);
        }

        floorHeight_ = state.floorHeight;
        return {};
    }

    std::expected<void, Error> World::restore(const SceneState& state)
    {
        if (auto ok = requireEdit("restore"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }
        if (auto restored = restoreInternal(state); !restored)
            return std::unexpected(restored.error());
        dirty_ = true;
        return {};
    }

    std::expected<void, Error> World::reset(const SceneState& state)
    {
        // Описания проверяются до изменения мира — как при restore.
        if (auto restored = restoreInternal(state); !restored)
            return std::unexpected(restored.error());

        baseline_ = SceneState{};
        hasBaseline_ = false;
        scenePath_.clear();
        dirty_ = false;
        damage_.clear();
        lifecycle_.cancelPending();
        accumulator_ = 0.0;
        mode_ = SceneMode::Edit;
        return {};
    }

    std::expected<void, Error> World::save(const std::string& path)
    {
        // В Simulation сохранение недоступно (Engine_Logic § 2).
        if (auto ok = requireEdit("save"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }

        // В Pause снимок содержит и результаты моделирования (§ 7.2).
        const SceneState state = capture();
        if (auto saved = saveSceneFile(path, state); !saved)
        {
            recordError(saved.error());
            return std::unexpected(saved.error());
        }

        // Только после успешной атомарной записи (§ 7.3).
        baseline_ = state;
        hasBaseline_ = true;
        dirty_ = false;
        scenePath_ = path;
        return {};
    }

    std::expected<void, Error> World::load(const std::string& path)
    {
        if (auto ok = requireEdit("load"); !ok)
        {
            recordError(ok.error());
            return std::unexpected(ok.error());
        }

        // 1–3. Файл, версия формата, глобальные параметры.
        auto state = loadSceneFile(path);
        if (!state)
        {
            recordError(state.error());
            return std::unexpected(state.error());
        }

        // 5–7. Объекты и компоненты строятся и проверяются до замены активного World;
        //      при ошибке текущая сцена остаётся (§ 3).
        if (auto restored = restoreInternal(*state); !restored)
            return std::unexpected(restored.error());

        // 8–10. Замена прошла: загруженное состояние — последнее сохранённое, режим Edit.
        baseline_ = std::move(*state);
        hasBaseline_ = true;
        dirty_ = false;
        scenePath_ = path;
        damage_.clear();
        lifecycle_.cancelPending();
        accumulator_ = 0.0;
        mode_ = SceneMode::Edit;
        return {};
    }

    // --- Интеграция ---------------------------------------------------------------------------

    void World::setPhysics(IPhysicsStep* physics)
    {
        physics_ = physics;
        if (physics_ == nullptr)
            return;

        // Существующие объекты физика получает сразу: тела могут существовать в
        // несимулируемом состоянии для подготовки (Engine_Logic § 4).
        std::vector<WorldObject*> objects;
        registry_.enumerate(objects);
        for (WorldObject* object : objects)
            physics_->objectAdded(*object);
    }
} // namespace wos
