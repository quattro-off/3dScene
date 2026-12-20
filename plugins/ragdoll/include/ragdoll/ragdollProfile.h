#pragma once

// RagdollProfile — конфигурация физической модели персонажа (спецификация § 11):
// параметры мира, физические тела, соединения и фильтр self-collision.
// Профиль — отдельный ресурс: одновременно им могут пользоваться несколько
// экземпляров. Для версии 1.0 используется единственный профиль typeV_human.xml.
//
// Профиль загружается против скелета в bind pose: из bind pose берутся суставные
// точки, длины сегментов и рамки тел (§ 10.4). Значения по умолчанию в структурах
// соответствуют элементам, которых нет в XML.
//
// Единицы: метры, килограммы, секунды. Углы в профиле — градусы; в радианы
// переводятся на границе с Jolt Physics (§ 12.3).

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <osg/Matrixd>
#include <osg/Vec3d>

namespace ragdoll
{
    class SkeletonAdapter;

    // Рамка тела (§ 10.4): оси, в которых заданы коллайдер и смещение его центра.
    enum class BodyFrame : uint8_t
    {
        Segment,    // Y — вдоль сегмента к дистальному суставу, Z — ось сгибания
        BindWorld   // оси bind pose: X — вперёд, Y — вверх, Z — вправо
    };

    enum class ColliderType : uint8_t
    {
        Box,
        Sphere,
        Capsule      // ось — локальная ось Y рамки тела
    };

    // Форма коллайдера, размеры и смещение центра в рамке тела.
    struct ColliderSettings
    {
        ColliderType type = ColliderType::Sphere;
        osg::Vec3d halfExtents;      // box: полуразмеры по X, Y, Z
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

        osg::Matrixd inertia{};      // тензор инерции; используется, только если hasInertia
        bool hasInertia = false;
        double friction = 0.5;
        double restitution = 0.0;
        double linearDamping = 0.05;
        double angularDamping = 0.3;
        double maxLinearVelocity = 30.0;     // м/с
        double maxAngularVelocity = 30.0;    // рад/с

        // Заполняется загрузчиком по bind pose скелета (§ 10.4, § 11.1).
        osg::Matrixd boneToBody{};   // T_bone_body: от системы управляющей кости к рамке тела
        double segmentLength = 0.0;  // от сустава driver до сустава tip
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

    // Соединение двух тел. Пределы — в градусах от bind pose, в осях § 10.7.
    struct JointSettings
    {
        std::string parent;
        std::string child;
        JointType type = JointType::SixDof;
        HingeBend bend = HingeBend::Forward;     // только для hinge

        double flexionMin = 0.0;
        double flexionMax = 0.0;
        double lateralMin = 0.0;
        double lateralMax = 0.0;
        double twistMin = 0.0;
        double twistMax = 0.0;
        double hingeMin = 0.0;                   // hinge
        double hingeMax = 0.0;
        double swingHalfAngle = 0.0;             // swingTwist: полуугол конуса качания

        // Заполняется загрузчиком по bind pose скелета: анатомические оси сустава
        // в мировых координатах bind pose.
        osg::Vec3d segment;         // s — вдоль дочернего сегмента, к дистальному суставу
        osg::Vec3d flexionAxis;     // s x f
        osg::Vec3d lateralAxis;     // s x l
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

        int version = 0;
        osg::Vec3d forward{1.0, 0.0, 0.0};       // оси персонажа в bind pose (§ 10.7)
        osg::Vec3d up{0.0, 1.0, 0.0};
        WorldSettings world;
        std::vector<BodySettings> bodies;
        std::vector<JointSettings> joints;

        // Пары идентификаторов тел, столкновения между которыми отключены (§ 13.3).
        std::vector<std::pair<std::string, std::string>> disabledCollisionPairs;

        // Индекс тела по идентификатору; npos — тела нет.
        size_t bodyIndex(const std::string& id) const;
    };

    // Загружает профиль из XML и проверяет его против bind pose скелета (§ 11.3):
    // сумма масс, дерево соединений, рост скелета, отношение масс, рамки тел.
    // false — профиль некорректен, текст ошибки — в error; профиль не меняется.
    bool loadRagdollProfile(const std::string& path, const SkeletonAdapter& skeleton,
                            RagdollProfile& profile, std::string& error);
} // namespace ragdoll
