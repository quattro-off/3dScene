#pragma once

// RagdollProfile — конфигурация физической модели персонажа (спецификация § 11):
// параметры мира, физические тела, соединения и фильтр self-collision.
// Профиль — отдельный ресурс: одновременно им могут пользоваться несколько
// экземпляров. Для версии 1.0 используется единственный профиль typeV_human.xml.
//
// Профиль загружается против скелета в bind pose: из bind pose берутся суставные
// точки, длины сегментов, рамки тел (§ 10.4) и оси суставов (§ 10.7). Значения
// по умолчанию в структурах соответствуют элементам, которых нет в XML.
//
// Единицы: метры, килограммы, секунды. Углы в профиле — градусы; в радианы
// переводятся на границе с Jolt Physics (§ 12.3).

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <osg/Matrixd>
#include <osg/Quatd>
#include <osg/Vec3d>

#include "ragdollTypes.h"

namespace ragdoll
{
    class SkeletonAdapter;

    // Рамка тела (§ 10.4): оси, в которых заданы коллайдер и смещение его центра.
    // Начало рамки — сустав управляющей кости.
    enum class BodyFrame : uint8_t
    {
        Segment,    // Y — вдоль сегмента к дистальному суставу, Z — ось сгибания, X = Y x Z
        BindWorld   // оси bind pose: X — вперёд, Y — вверх, Z — вправо
    };

    enum class ColliderType : uint8_t
    {
        Box,
        Sphere,
        Capsule      // ось — локальная ось Y рамки тела; полная длина — длина сегмента
    };

    // Форма коллайдера, размеры и смещение центра в рамке тела.
    struct ColliderSettings
    {
        ColliderType type = ColliderType::Sphere;
        osg::Vec3d halfExtents;      // box: полуразмеры по X, Y, Z рамки тела
        double radius = 0.0;         // sphere, capsule
        osg::Vec3d position;         // смещение центра коллайдера в рамке тела
    };

    // Физическое тело сегмента.
    struct BodySettings
    {
        std::string id;
        std::string driver;          // управляющая кость
        std::string tip;             // дистальный сустав сегмента
        double mass = 0.0;
        BodyFrame frame = BodyFrame::Segment;
        ColliderSettings collider;

        osg::Matrixd inertia{};      // тензор инерции относительно центра масс в осях
                                      // рамки тела: диагональ --- моменты инерции, вне
                                      // диагонали --- центробежные моменты; только если hasInertia
        bool hasInertia = false;
        double friction = 0.5;
        double restitution = 0.0;
        double linearDamping = 0.02;  // мало: свободное падение за 1 с отличается от g*t^2/2
                                      // менее чем на 0,6 % (допуск 1 %, ТЗ § 12, п. 5)
        double angularDamping = 0.3;
        double maxLinearVelocity = 30.0;     // м/с
        double maxAngularVelocity = 30.0;    // рад/с

        // Заполняется загрузчиком по bind pose скелета (§ 10.4, § 10.7).
        osg::Vec3d segment;                   // s — единичный вектор от сустава driver к суставу tip
        double segmentLength = 0.0;           // от сустава driver до сустава tip
        osg::Quatd boneToBody;                // от рамки управляющей кости к рамке тела:
                                              // v_body = boneToBody * v_bone,
                                              // q_world_body = inverse(boneToBody) * q_world_bone
        osg::Vec3d centerOfMass;              // центр масс в рамке тела (по коллайдеру)
    };

    enum class JointType : uint8_t
    {
        SixDof,
        Hinge,
        SwingTwist
    };

    // Направление сгибания шарнира (§ 10.7).
    enum class HingeBend : uint8_t
    {
        Forward,     // при положительном угле дистальный конец уходит вперёд
        Backward
    };

    // Соединение двух тел. Суставная точка — сустав управляющей кости дочернего тела.
    // Пределы — в градусах от bind pose, в осях § 10.7.
    struct JointSettings
    {
        std::string parent;
        std::string child;
        JointType type = JointType::SixDof;
        HingeBend bend = HingeBend::Forward;     // только для hinge

        double flexionMin = 0.0;                 // sixDof: сгибание, ось s x f
        double flexionMax = 0.0;
        double lateralMin = 0.0;                 // sixDof: отведение, ось s x l
        double lateralMax = 0.0;
        double twistMin = 0.0;                   // sixDof, swingTwist: скручивание вокруг s
        double twistMax = 0.0;
        double hingeMin = 0.0;                   // hinge: пределы поворота вокруг оси шарнира
        double hingeMax = 0.0;
        double swingHalfAngle = 0.0;             // swingTwist: полуугол конуса качания

        // Заполняется загрузчиком по bind pose скелета: анатомические оси сустава
        // в мировых координатах bind pose, единичные.
        osg::Vec3d segment;                      // s — вдоль дочернего сегмента, к дистальному суставу
        osg::Vec3d flexionAxis;                  // s x f; для hinge — ось шарнира по направлению
                                                  // родительского сегмента (bend)
        osg::Vec3d lateralAxis;                  // s x l; для hinge и swingTwist — нулевой
    };

    // Пороги перехода в Stable и принудительной стабилизации (§ 15).
    struct StabilizationSettings
    {
        double linearSpeedThreshold = 0.05;      // м/с
        double angularSpeedThreshold = 0.15;     // рад/с
        double positionDeltaThreshold = 0.005;   // м, перемещение за время подтверждения
        double rotationDeltaThreshold = 0.0087;  // рад, поворот за время подтверждения
        double confirmationTime = 0.5;           // с
        double maxActiveTime = 30.0;             // с; затем принудительная стабилизация
        double killHeight = -100.0;              // м; нижняя граница объёма сцены
    };

    // Блок <world>: параметры, общие для всех экземпляров.
    struct WorldSettings
    {
        double totalMass = 0.0;                  // контрольная сумма масс тел, кг
        osg::Vec3d gravity{0.0, -9.81, 0.0};     // м/с²
        double fixedTimestep = 1.0 / 60.0;       // с
        int substeps = 2;
        int maxStepsPerFrame = 5;
        double maxMassRatio = 10.0;              // отношение масс соединённых тел
        bool massStabilizationEnabled = true;
        StabilizationSettings stabilization;
    };

    struct RagdollProfile
    {
        static constexpr size_t npos = static_cast<size_t>(-1);

        // Поддерживаемая версия формата.
        static constexpr int formatVersion = 2;

        int version = 0;
        std::string status;                      // статус значений, например "provisional"
        osg::Vec3d forward{1.0, 0.0, 0.0};       // оси персонажа в bind pose (§ 10.7)
        osg::Vec3d up{0.0, 1.0, 0.0};
        std::string source;                      // скелет, для которого составлен профиль
        WorldSettings world;
        std::vector<BodySettings> bodies;
        std::vector<JointSettings> joints;

        // Мировые преобразования рамок тел в bind pose (заполняет загрузчик): по ним
        // определяются пары тел, коллайдеры которых перекрываются в позе файла (§ 13.3).
        std::vector<BodyTransform> bindPose;

        // Пары идентификаторов тел, столкновения между которыми отключены (§ 13.3).
        std::vector<std::pair<std::string, std::string>> disabledCollisionPairs;

        // Индекс тела по идентификатору; npos — тела нет.
        size_t bodyIndex(const std::string& id) const;
    };

    // Загружает профиль из XML и проверяет его против bind pose скелета (§ 11.3):
    // версия формата, суммы масс, дерево соединений, рост скелета, коллайдеры,
    // пределы шарниров; заполняет рамки тел, длины сегментов и оси суставов.
    // Скелет должен быть в bind pose (поза на момент создания адаптера).
    // false — профиль некорректен, текст ошибки — в error; профиль не меняется.
    // report (необязательный) — отчёт загрузки: скорректированные массы и суммарная
    // масса после коррекции.
    bool loadRagdollProfile(const std::string& path, const SkeletonAdapter& skeleton,
                            RagdollProfile& profile, std::string& error,
                            std::string* report = nullptr);

    // Дубль loadRagdollProfile для JSON-файла (typeV_human.json): тот же разбор
    // полей и те же проверки против bind pose скелета (§ 11.3); данные — JSON
    // вместо XML. Валидация и вывод величин по bind pose не зависят от формата.
    bool loadRagdollProfileJson(const std::string& path, const SkeletonAdapter& skeleton,
                                RagdollProfile& profile, std::string& error,
                                std::string* report = nullptr);
} // namespace ragdoll
