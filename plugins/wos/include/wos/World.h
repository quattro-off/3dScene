#pragma once

// World (Classes § 4.1; Engine_Logic § 1–§ 10): загруженная объектная обстановка.
// Управляет реестром, созданием и удалением объектов, доступом к системам, снимками
// состояния и передачей данных сериализатору. OpenGL не вызывает: GUI и рендер —
// в приложении.
//
// Режимы (Engine_Logic § 1–§ 2): Edit — физика, AI, контроллеры, Animation и Ragdoll
// не обновляются, объекты редактируются; Simulation — обновляются, редактирование
// запрещено; Pause — системы заморожены, редактирование и сохранение разрешены.
// Play берёт SimulationBaseline из последнего сохранённого состояния (пока сцена не
// сохранялась — из состояния на момент Play), Stop восстанавливает его.
//
// Кадр (Engine_Logic § 5.1): frame(deltaTime) действует только в Simulation —
// фиксированные подшаги: контроллеры → физика (IPhysicsStep) → DamageSystem →
// безопасная очередь создания/удаления. Удаление физических тел — на границе шага,
// не из callback столкновения (Classes § 4.5).
//
// Состояние: один механизм для baseline, Save, Load и Stop — SceneState
// (SceneState.h, SceneFile.h). В Simulation сохранение недоступно: для сохранения
// результата — Pause → Save.

#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "DamageSystem.h"
#include "ObjectFactory.h"
#include "ObjectLifecycle.h"
#include "ObjectRegistry.h"
#include "SceneFile.h"
#include "wosTypes.h"

namespace wos
{
    class World;
    class WorldObject;

    // Физический шаг — публичный интерфейс интеграции физики (Classes § 8; шаг 2
    // реализует его над Jolt Physics). Все вызовы — из потока приложения, между
    // ними физика телами объектов мира не владеет: WOS передаёт описания тел и
    // коллизий, результаты физики применяются к Transform.
    class IPhysicsStep
    {
    public:
        virtual ~IPhysicsStep() = default;

        // Объект опубликован: создан, восстановлен или загружен.
        virtual void objectAdded(WorldObject& object) { (void)object; }
        // Объект покидает мир: снять тело и коллизию. Безопасная фаза — граница
        // шага или Edit/Pause, не callback столкновения.
        virtual void objectRemoving(WorldObject& object) { (void)object; }
        // Описание или Transform объекта изменены редактором или восстановлены
        // (Engine_Logic § 4, § 6.2): синхронизировать тело без физического шага.
        virtual void objectModified(WorldObject& object) { (void)object; }
        // Фиксированный шаг: физика и запись результатов в Transform.
        virtual void step(World& world, double fixedDeltaTime) = 0;
        // Моделирование начинается или возобновляется (Engine_Logic § 5, § 6.3):
        // активировать тела и связи, синхронизировать изменённые тела.
        virtual void simulationStarted(World& world) { (void)world; }
        // Моделирование приостановлено: физическое время остановлено.
        virtual void simulationPaused() {}
        // Моделирование прекращено (Stop): представления снимаются до восстановления.
        virtual void simulationStopped() {}
    };

    class World
    {
    public:
        using DeathHandler = DamageSystem::DeathHandler;
        using DiagnosticHandler = std::function<void(const Error&)>;

        // Фиксированный шаг (Engine_Logic § 5.1): накопленное время ограничивается,
        // за кадр — не более maxSubsteps подшагов.
        struct Timing
        {
            double fixedTimestep = 1.0 / 60.0;    // с
            int maxSubsteps = 5;
            double maxFrameTime = 0.25;           // с; шаг кадра больше обрезается
        };

        World();
        ~World();

        World(const World&) = delete;
        World& operator=(const World&) = delete;

        // --- Глобальные параметры ---------------------------------------------------

        // Высота пола (y), м. По умолчанию 0 (Classes § 10); хранится в Scene File.
        double floorHeight() const { return floorHeight_; }
        std::expected<void, Error> setFloorHeight(double height);

        // --- Режимы (Engine_Logic § 1, § 2) ------------------------------------------

        SceneMode mode() const { return mode_; }

        // Редактирование разрешено вне Simulation.
        bool canEdit() const { return mode_ != SceneMode::Simulation; }

        // Несохранённые изменения: правки после последнего Save/Load или состояние,
        // отличающееся от baseline (результаты моделирования). Save сбрасывает.
        bool isDirty() const;

        // Путь последнего успешного save/load; пуст, пока сцена не сохранялась.
        const std::string& scenePath() const { return scenePath_; }

        // Edit → Simulation (Engine_Logic § 5): физика и связи активируются, аккумулятор
        // времени обнуляется. Baseline — последнее сохранённое состояние (Save/Load);
        // пока сцена не сохранялась — состояние на момент Play. Правки до Play,
        // не сохранённые к этому моменту, Stop отбросит: GUI предлагает Save или Cancel
        // до запуска, молчаливого сохранения нет (§ 5, п. 3).
        std::expected<void, Error> play();

        // Simulation → Pause (§ 6.1): системы останавливаются, состояние фиксируется.
        std::expected<void, Error> pause();

        // Pause → Simulation (§ 6.3): изменённые тела синхронизируются.
        std::expected<void, Error> resume();

        // Simulation/Pause → Edit (§ 8): отложенные операции отменяются, мир
        // приводится к baseline. Несохранённое теряется: для сохранения — Pause → Save.
        std::expected<void, Error> stop();

        // --- Кадр ------------------------------------------------------------------------

        const Timing& timing() const { return timing_; }
        std::expected<void, Error> setTiming(const Timing& timing);

        // Шаг кадра в секундах. Вне Simulation ничего не делает; отрицательное или
        // нечисловое значение приравнивается к нулю.
        void frame(double deltaTime);

        // Число фиксированных подшагов с момента Play (статус, тесты).
        uint64_t stepCount() const { return stepCount_; }

        // --- Редактор: Edit и Pause --------------------------------------------------

        // Создаёт объект по описанию (категория — state.category; id игнорируется —
        // выдаётся новый). aboveFloor — поднять origin над полом: y = floor_height +
        // aboveFloor, иначе берётся state.transform. Ошибка — описание некорректно,
        // объект не публикуется.
        std::expected<ObjectID, Error> create(const ObjectState& state,
                                              std::optional<double> aboveFloor = std::nullopt);

        std::expected<void, Error> destroy(ObjectID id);
        std::expected<void, Error> rename(ObjectID id, const std::string& name);

        // Задаёт Transform: проверяется, кватернион нормируется; физика получает
        // уведомление без шага (Engine_Logic § 4).
        std::expected<void, Error> setTransform(ObjectID id, const Transform& transform);

        // Полная перезапись состояния объекта той же категории (инспектор); id
        // описания игнорируется.
        std::expected<void, Error> setObjectState(ObjectID id, const ObjectState& state);

        // Правка полей напрямую (компоненты, transform()): редактор завершает её
        // вызовом — фиксирует несохранённые изменения и синхронизирует физику.
        std::expected<void, Error> notifyModified(ObjectID id);

        // --- Игровые операции (Simulation): исполняются на границе подшага -----------

        void queueSpawn(ObjectState state) { lifecycle_.queueSpawn(std::move(state)); }
        void queueDestroy(ObjectID id) { lifecycle_.queueDestroy(id); }
        void queueDamage(const DamageEvent& event) { damage_.queue(event); }

        size_t pendingSpawns() const { return lifecycle_.pendingSpawns(); }
        size_t pendingDestroys() const { return lifecycle_.pendingDestroys(); }
        size_t pendingDamage() const { return damage_.pendingCount(); }

        // --- Доступ ---------------------------------------------------------------------

        size_t objectCount() const { return registry_.count(); }

        WorldObject* find(ObjectID id) { return registry_.find(id); }
        const WorldObject* find(ObjectID id) const { return registry_.find(id); }

        template <typename T>
        T* findAs(ObjectID id)
        {
            return registry_.findAs<T>(id);
        }

        template <typename T>
        const T* findAs(ObjectID id) const
        {
            return registry_.findAs<T>(id);
        }

        void enumerate(std::vector<WorldObject*>& out) const { registry_.enumerate(out); }

        // Все объекты типа T (Character, PhysicalAsset, ...) в порядке создания.
        template <typename T>
        void enumerate(std::vector<T*>& out) const
        {
            registry_.enumerate<T>(out);
        }

        ObjectRegistry& registry() { return registry_; }
        DamageSystem& damageSystem() { return damage_; }

        // Способы управления, реально доступные в проекте (Classes § 5.1).
        static std::vector<ControllerKind> availableControllers() { return ObjectFactory::availableControllers(); }

        // --- Состояние (Engine_Logic § 5.4, § 7, § 8) --------------------------------

        // Снимок: глобальные параметры и полное состояние объектов — конфигурация
        // и динамика (Transform, Health, Durability, Alive/Dead, скорости, состояния
        // контроллеров и времени анимации).
        SceneState capture() const;

        // Приводит мир к состоянию (Edit/Pause): созданные после снимка объекты
        // удаляются, отсутствующие воссоздаются с прежними ObjectID, остальные
        // перезаписываются. Проверка всех описаний — до изменения; при ошибке мир не
        // меняется. Помечает несохранённые изменения (редакторская операция).
        std::expected<void, Error> restore(const SceneState& state);

        bool hasBaseline() const { return hasBaseline_; }
        const SceneState& baseline() const { return baseline_; }

        // Новая сцена (GUI v0.1 § 10): заменяет содержимое мира заданным состоянием
        // (пустым или стартовым) после проверки описаний; baseline и путь файла
        // сбрасываются, несохранённых изменений нет, режим — Edit. Play после этого
        // берёт baseline из состояния на момент Play.
        std::expected<void, Error> reset(const SceneState& state = {});

        // Save в Edit/Pause (Engine_Logic § 7): в Pause сохраняется полное текущее
        // состояние. Успех — baseline заменён снимком, несохранённые изменения
        // сброшены; ошибка — прежний файл и baseline действительны.
        std::expected<void, Error> save(const std::string& path);

        // Load (Engine_Logic § 3): файл читается и проверяется, объекты строятся
        // только после успешной проверки; при ошибке текущий мир не меняется.
        // Загруженное состояние становится baseline, режим — Edit.
        std::expected<void, Error> load(const std::string& path);

        // --- Интеграция -------------------------------------------------------------------

        // Слушатель смерти персонажа (политики Ragdoll/Animation выполняет он).
        void setDeathHandler(DeathHandler handler) { damage_.setDeathHandler(std::move(handler)); }

        // Куда передавать ошибки операций (журнал, статусная строка GUI); пусто — только lastError().
        void setDiagnosticHandler(DiagnosticHandler handler) { diagnostic_ = std::move(handler); }
        const Error& lastError() const { return lastError_; }

        // Физический шаг; World его не владеет. nullptr — физики нет (тела описаны,
        // но не создаются). Существующие объекты получает через objectAdded().
        void setPhysics(IPhysicsStep* physics);

    private:
        std::expected<void, Error> requireEdit(const char* operation) const;
        void recordError(const Error& error);

        // Создаёт, регистрирует и публикует объект; markDirty — редакторская операция.
        std::expected<ObjectID, Error> publish(const ObjectState& state, std::optional<double> aboveFloor,
                                               bool markDirty);
        void removeObject(ObjectID id);
        void spawnNow(ObjectState& state);

        // Приводит мир к состоянию без смены режима и пометки изменений.
        std::expected<void, Error> restoreInternal(const SceneState& state);

        void stepOnce(double deltaTime);

        ObjectRegistry registry_;
        ObjectLifecycle lifecycle_;
        DamageSystem damage_;

        SceneMode mode_ = SceneMode::Edit;
        Timing timing_;
        double floorHeight_ = 0.0;
        double accumulator_ = 0.0;
        uint64_t stepCount_ = 0;
        uint64_t nextId_ = 1;

        bool dirty_ = false;
        bool hasBaseline_ = false;
        SceneState baseline_;
        std::string scenePath_;

        IPhysicsStep* physics_ = nullptr;
        DiagnosticHandler diagnostic_;
        Error lastError_;
    };

    // Описание объекта категории category с именем и ресурсом; остальное — по умолчанию.
    inline ObjectState makeObjectState(ObjectCategory category, std::string name, std::string resource)
    {
        ObjectState state;
        state.category = category;
        state.name = std::move(name);
        state.resource = std::move(resource);
        return state;
    }
} // namespace wos
