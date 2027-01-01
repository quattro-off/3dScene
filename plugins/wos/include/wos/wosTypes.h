#pragma once

// Общие типы World Object System (WOS, docs/Character/World_Object_System_*.md):
// устойчивый идентификатор объекта (Classes § 4.2), режим сцены (Engine_Logic § 1),
// категории и состояния объектов, команда кадра персонажа и явный результат
// операции с контекстом (Classes § 11). Только стандартная библиотека и osgMath;
// компоненты — в Components.h.
//
// Единицы (Classes § 10): расстояние — метры, масса — килограммы, время — секунды,
// скорость — м/с, угловая скорость — рад/с. Оси проекта: X — вперёд, Y — вверх,
// Z — вправо; пол — плоскость y = floor_height (по умолчанию 0).

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

#include <osg/Vec3d>

namespace wos
{
    // Устойчивый уникальный идентификатор объекта: не зависит от адреса в памяти,
    // выдаётся World при регистрации, не переиспользуется и сериализуется как есть.
    // 0 — недействительный идентификатор.
    struct ObjectID
    {
        uint64_t value = 0;

        constexpr bool isValid() const { return value != 0; }
        static constexpr ObjectID invalid() { return ObjectID{}; }
        static constexpr ObjectID of(uint64_t v) { return ObjectID{v}; }

        constexpr bool operator==(const ObjectID&) const = default;
        constexpr auto operator<=>(const ObjectID&) const = default;
    };

    // Хеш ObjectID для unordered_map.
    struct ObjectIDHash
    {
        size_t operator()(const ObjectID& id) const noexcept
        {
            return std::hash<uint64_t>{}(id.value);
        }
    };

    // Режим сцены (Engine_Logic § 1): Edit — редактирование; Simulation —
    // моделирование; Pause — моделирование заморожено, редактирование разрешено.
    // Stop — команда, а не состояние: выполняется синхронно и возвращает сцену в Edit.
    enum class SceneMode : uint8_t
    {
        Edit,
        Simulation,
        Pause
    };

    // Категория объекта (Classes § 3, § 5, § 6).
    enum class ObjectCategory : uint8_t
    {
        Character,
        PhysicalAsset,
        StaticAsset,
        StructuralAsset
    };

    // Состояние жизненного цикла экземпляра (Classes § 4.5).
    enum class LifecycleState : uint8_t
    {
        Active,
        PendingRemoval
    };

    // Состояние жизни Character (Classes § 5.3). Независимо от источника управления.
    enum class LifeState : uint8_t
    {
        Alive,
        Dead
    };

    // Политика посмертного поведения (Classes § 5.3): персонаж остаётся в мире,
    // удаляется, передаётся Ragdoll или проигрывает анимацию смерти. Две последние
    // выполняет слушатель события смерти: DamageSystem с Animation и Ragdoll
    // не связан (Classes § 12.9).
    enum class DeathPolicy : uint8_t
    {
        Remain,
        Remove,
        Ragdoll,
        Animation
    };

    // Тип повреждения — контекст события (Classes § 7). DamageSystem от него не зависит.
    enum class DamageType : uint8_t
    {
        Generic,
        Kinetic,
        Explosive,
        Environmental
    };

    // Походка и положение персонажа (Classes § 5.3) — те же значения, что
    // character::Gait и EUnitMovementStatus плагина персонажа; ядро WOS от плагина
    // не зависит, таблица соответствия — в привязке (шаг 2).
    enum class Gait : uint8_t
    {
        Slow,
        Walk,
        Run,
        Sprint
    };

    enum class Posture : uint8_t
    {
        Stand,
        Crouch,
        Prone
    };

    // Способ управления (Classes § 5.1). None — контроллера нет, персонаж стоит.
    enum class ControllerKind : uint8_t
    {
        None,
        Player,
        AI,
        Script,
        Hybrid
    };

    // Форма коллайдера (Classes § 5.2, § 6.4).
    enum class CollisionShapeType : uint8_t
    {
        Box,
        Sphere,
        Capsule
    };

    // Команда кадра (Classes § 5.1): что контроллер требует от персонажа за подшаг.
    // Только числа: выполняет команду World через привязку персонажа.
    struct CharacterCommand
    {
        osg::Vec3d moveDirection;           // желаемое направление в плоскости пола, оси мира; нулевой — стоять
        Gait gait = Gait::Walk;
        Posture posture = Posture::Stand;
        double lookYaw = 0.0;               // рад, поворот головы вправо за подшаг
        double lookPitch = 0.0;             // рад, вверх за подшаг

        bool moving() const { return moveDirection.length2() > 0.0; }
        bool operator==(const CharacterCommand&) const = default;
    };

    // Состояние контроллера, которое сериализуется для Resume (Engine_Logic § 7.2).
    struct ControllerState
    {
        double heading = 0.0;               // рад, азимут взгляда игрока: 0 — вдоль +X, положительный — вправо
        double time = 0.0;                  // с, время сценария ScriptController

        bool operator==(const ControllerState&) const = default;
    };

    // Коды ошибок (Classes § 11): ошибка возвращается как явный результат с контекстом.
    enum class ErrorCode : uint8_t
    {
        InvalidArgument,                    // некорректные имя, ресурс, конфигурация или число
        NotFound,                           // объект с таким ObjectID не зарегистрирован
        WrongMode,                          // операция не разрешена в текущем режиме сцены
        IoFailure,                          // файл не прочитан или не записан
        BadFormat,                          // Scene File некорректен или другой версии
        Internal
    };

    // Ошибка с контекстом: код, текст, объект и ресурс, к которым относится.
    struct Error
    {
        ErrorCode code = ErrorCode::Internal;
        std::string message;
        ObjectID object = ObjectID::invalid();
        std::string resource;

        Error() = default;

        Error(ErrorCode code_, std::string message_, ObjectID object_ = ObjectID::invalid(),
              std::string resource_ = {})
            : code(code_), message(std::move(message_)), object(object_), resource(std::move(resource_))
        {
        }

        // Текст для журнала и GUI: «[код] сообщение — объект N — ресурс».
        std::string text() const;
    };

    // Имена значений — для Scene File, GUI и журнала. parse* возвращают false,
    // если такого имени нет (состояние out не меняется).
    const char* toString(SceneMode value);
    const char* toString(ObjectCategory value);
    const char* toString(LifecycleState value);
    const char* toString(LifeState value);
    const char* toString(DeathPolicy value);
    const char* toString(DamageType value);
    const char* toString(Gait value);
    const char* toString(Posture value);
    const char* toString(ControllerKind value);
    const char* toString(CollisionShapeType value);
    const char* toString(ErrorCode value);

    bool parseSceneMode(const std::string& text, SceneMode& out);
    bool parseObjectCategory(const std::string& text, ObjectCategory& out);
    bool parseLifeState(const std::string& text, LifeState& out);
    bool parseDeathPolicy(const std::string& text, DeathPolicy& out);
    bool parseDamageType(const std::string& text, DamageType& out);
    bool parseGait(const std::string& text, Gait& out);
    bool parsePosture(const std::string& text, Posture& out);
    bool parseControllerKind(const std::string& text, ControllerKind& out);
    bool parseCollisionShapeType(const std::string& text, CollisionShapeType& out);
} // namespace wos
