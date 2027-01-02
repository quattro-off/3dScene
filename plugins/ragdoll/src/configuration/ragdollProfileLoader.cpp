#include "ragdoll/ragdollProfile.h"

#include "tinyxml2.h"
#include <nlohmann/json.hpp>

#include <osg/mathCompat.h>

#include "ragdoll/poseConverter.h"
#include "ragdoll/skeletonAdapter.h"
#include "ragdoll/skeletonMapping.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ragdoll
{
    size_t RagdollProfile::bodyIndex(const std::string& id) const
    {
        for (size_t i = 0; i < bodies.size(); ++i)
            if (bodies[i].id == id)
                return i;
        return npos;
    }

    namespace
    {
        namespace xml = ::tinyxml2;

        constexpr size_t npos = RagdollProfile::npos;

        // Допуск контрольной суммы масс и правдоподобный рост скелета (§ 11.3, § 2.3).
        constexpr double totalMassTolerance = 0.001;
        constexpr double minHeight = 1.0;
        constexpr double maxHeight = 2.5;
        // Допуск отклонения текущей позы скелета от bind pose: метры и единица минус
        // модуль скалярного произведения кватернионов.
        // Минимальная длина сегмента, для которой ещё определяются рамка и оси.
        constexpr double minimumSegmentLength = 1.0e-4;

        bool fail(std::string& error, const std::string& message)
        {
            error = message;
            return false;
        }

        // Число для сообщений.
        std::string show(double value)
        {
            std::ostringstream stream;
            stream << value;
            return stream.str();
        }

        // --- Разбор чисел ---------------------------------------------------------------

        // Текст --- ровно Count конечных чисел.
        template <size_t Count>
        bool readNumbers(const char* text, double (&values)[Count])
        {
            if (!text) return false;
            std::istringstream stream(text);
            for (double& value : values)
                if (!(stream >> value) || !std::isfinite(value)) return false;

            char tail = 0;
            return !(stream >> tail);
        }

        bool readNumber(const char* text, double& value)
        {
            double values[1]{};
            if (!readNumbers(text, values)) return false;
            value = values[0];
            return true;
        }

        bool readVector(const char* text, osg::Vec3d& value)
        {
            double values[3]{};
            if (!readNumbers(text, values)) return false;
            value = osg::Vec3d(values[0], values[1], values[2]);
            return true;
        }

        bool readInt(const char* text, int& value)
        {
            if (!text) return false;
            std::istringstream stream(text);
            int parsed = 0;
            char tail = 0;
            if (!(stream >> parsed) || (stream >> tail)) return false;
            value = parsed;
            return true;
        }

        // Обязательный атрибут --- число.
        bool needAttribute(const xml::XMLElement& element, const char* name, double& value,
                           std::string& error, const std::string& context)
        {
            if (readNumber(element.Attribute(name), value)) return true;
            return fail(error, context + ": attribute '" + name + "' is missing or not a number");
        }

        // Обязательный элемент с текстом; read разбирает текст элемента.
        template <typename Read>
        bool needElement(const xml::XMLElement& parent, const char* name, const char* what,
                         std::string& error, const std::string& context, Read read)
        {
            const xml::XMLElement* element = parent.FirstChildElement(name);
            if (element && read(element->GetText())) return true;
            return fail(error, context + ": element <" + name + "> is missing or not " + what);
        }

        bool needNumber(const xml::XMLElement& parent, const char* name, double& value,
                        std::string& error, const std::string& context)
        {
            return needElement(parent, name, "a number", error, context,
                               [&](const char* text) { return readNumber(text, value); });
        }

        bool needVector(const xml::XMLElement& parent, const char* name, osg::Vec3d& value,
                        std::string& error, const std::string& context)
        {
            return needElement(parent, name, "a vector of three numbers", error, context,
                               [&](const char* text) { return readVector(text, value); });
        }

        bool needInt(const xml::XMLElement& parent, const char* name, int& value,
                     std::string& error, const std::string& context)
        {
            return needElement(parent, name, "an integer", error, context,
                               [&](const char* text) { return readInt(text, value); });
        }

        // --- Разбор элементов профиля ---------------------------------------------------

        bool parseRoot(const xml::XMLElement& root, RagdollProfile& profile, std::string& error)
        {
            if (root.QueryIntAttribute("version", &profile.version) != xml::XML_SUCCESS)
                return fail(error, "<ragdollProfile>: attribute 'version' is missing or not an integer");
            if (profile.version != RagdollProfile::formatVersion)
                return fail(error, "<ragdollProfile>: version " + std::to_string(profile.version) +
                                   " is not supported, expected " +
                                   std::to_string(RagdollProfile::formatVersion));

            if (const char* status = root.Attribute("status")) profile.status = status;
            if (!readNumber(root.Attribute("totalMass"), profile.world.totalMass))
                return fail(error, "<ragdollProfile>: attribute 'totalMass' is missing or not a number");

            if (const xml::XMLElement* skeleton = root.FirstChildElement("skeleton"))
            {
                if (const char* source = skeleton->Attribute("source")) profile.source = source;
                if (skeleton->Attribute("forward") &&
                    !readVector(skeleton->Attribute("forward"), profile.forward))
                    return fail(error, "<skeleton>: attribute 'forward' is not a vector of three numbers");
                if (skeleton->Attribute("up") && !readVector(skeleton->Attribute("up"), profile.up))
                    return fail(error, "<skeleton>: attribute 'up' is not a vector of three numbers");
            }
            return true;
        }

        bool parseWorld(const xml::XMLElement& root, WorldSettings& world, std::string& error)
        {
            const xml::XMLElement* element = root.FirstChildElement("world");
            if (!element) return fail(error, "<world> is missing");
            const std::string context = "<world>";

            if (element->FirstChildElement("gravity") &&
                !needVector(*element, "gravity", world.gravity, error, context)) return false;
            if (element->FirstChildElement("fixedTimestep") &&
                !needNumber(*element, "fixedTimestep", world.fixedTimestep, error, context)) return false;
            if (element->FirstChildElement("substeps") &&
                !needInt(*element, "substeps", world.substeps, error, context)) return false;
            if (element->FirstChildElement("maxStepsPerFrame") &&
                !needInt(*element, "maxStepsPerFrame", world.maxStepsPerFrame, error, context)) return false;

            if (const xml::XMLElement* stabilization = element->FirstChildElement("stabilization"))
            {
                StabilizationSettings& settings = world.stabilization;
                const std::string where = context + "/<stabilization>";
                if (!needNumber(*stabilization, "linearSpeedThreshold", settings.linearSpeedThreshold, error, where)) return false;
                if (!needNumber(*stabilization, "angularSpeedThreshold", settings.angularSpeedThreshold, error, where)) return false;
                if (!needNumber(*stabilization, "positionDeltaThreshold", settings.positionDeltaThreshold, error, where)) return false;
                if (!needNumber(*stabilization, "rotationDeltaThreshold", settings.rotationDeltaThreshold, error, where)) return false;
                if (!needNumber(*stabilization, "confirmationTime", settings.confirmationTime, error, where)) return false;
                if (!needNumber(*stabilization, "maxActiveTime", settings.maxActiveTime, error, where)) return false;
                if (!needNumber(*stabilization, "killHeight", settings.killHeight, error, where)) return false;
            }

            if (const xml::XMLElement* mass = element->FirstChildElement("massStabilization"))
            {
                const std::string where = context + "/<massStabilization>";
                if (mass->Attribute("maxRatio") &&
                    !readNumber(mass->Attribute("maxRatio"), world.maxMassRatio))
                    return fail(error, where + ": attribute 'maxRatio' is not a number");
                if (const char* enabled = mass->Attribute("enabled"))
                {
                    if (!std::strcmp(enabled, "true")) world.massStabilizationEnabled = true;
                    else if (!std::strcmp(enabled, "false")) world.massStabilizationEnabled = false;
                    else return fail(error, where + ": attribute 'enabled' must be \"true\" or \"false\"");
                }
            }
            return true;
        }

        bool parseBody(const xml::XMLElement& element, BodySettings& body, std::string& error)
        {
            const char* id = element.Attribute("id");
            const char* driver = element.Attribute("driver");
            const char* tip = element.Attribute("tip");
            if (!id || !*id) return fail(error, "<body>: attribute 'id' is missing");
            if (!driver || !*driver) return fail(error, "body '" + std::string(id) + "': attribute 'driver' is missing");
            if (!tip || !*tip) return fail(error, "body '" + std::string(id) + "': attribute 'tip' is missing");

            body.id = id;
            body.driver = driver;
            body.tip = tip;
            const std::string context = "body '" + body.id + "'";

            if (const char* frame = element.Attribute("frame"))
            {
                if (!std::strcmp(frame, "segment")) body.frame = BodyFrame::Segment;
                else if (!std::strcmp(frame, "bindWorld")) body.frame = BodyFrame::BindWorld;
                else return fail(error, context + ": unknown frame '" + frame + "'");
            }

            if (!needNumber(element, "mass", body.mass, error, context)) return false;

            const xml::XMLElement* collider = element.FirstChildElement("collider");
            if (!collider) return fail(error, context + ": element <collider> is missing");
            const char* type = collider->Attribute("type");
            if (!type) return fail(error, context + ": <collider> has no attribute 'type'");
            const std::string colliderContext = context + "/<collider type=\"" + type + "\">";

            if (!std::strcmp(type, "box"))
            {
                body.collider.type = ColliderType::Box;
                if (!readVector(collider->Attribute("halfExtents"), body.collider.halfExtents))
                    return fail(error, colliderContext + ": attribute 'halfExtents' is missing or not a vector of three numbers");
            }
            else if (!std::strcmp(type, "sphere")) body.collider.type = ColliderType::Sphere;
            else if (!std::strcmp(type, "capsule")) body.collider.type = ColliderType::Capsule;
            else return fail(error, context + ": unknown collider type '" + type + "'");

            if (body.collider.type != ColliderType::Box &&
                !needAttribute(*collider, "radius", body.collider.radius, error, colliderContext)) return false;
            if (collider->Attribute("position") &&
                !readVector(collider->Attribute("position"), body.collider.position))
                return fail(error, colliderContext + ": attribute 'position' is not a vector of three numbers");

            // Необязательные параметры; отсутствующие остаются по умолчанию.
            if (element.FirstChildElement("friction") &&
                !needNumber(element, "friction", body.friction, error, context)) return false;
            if (element.FirstChildElement("restitution") &&
                !needNumber(element, "restitution", body.restitution, error, context)) return false;
            if (element.FirstChildElement("maxLinearVelocity") &&
                !needNumber(element, "maxLinearVelocity", body.maxLinearVelocity, error, context)) return false;
            if (element.FirstChildElement("maxAngularVelocity") &&
                !needNumber(element, "maxAngularVelocity", body.maxAngularVelocity, error, context)) return false;

            if (const xml::XMLElement* damping = element.FirstChildElement("damping"))
            {
                if (damping->Attribute("linear") &&
                    !readNumber(damping->Attribute("linear"), body.linearDamping))
                    return fail(error, context + ": <damping> attribute 'linear' is not a number");
                if (damping->Attribute("angular") &&
                    !readNumber(damping->Attribute("angular"), body.angularDamping))
                    return fail(error, context + ": <damping> attribute 'angular' is not a number");
            }

            // Явный тензор инерции: переопределение вычисленного движком.
            if (const xml::XMLElement* inertia = element.FirstChildElement("inertia"))
            {
                double values[6]{};
                const char* names[6] = {"ixx", "ixy", "ixz", "iyy", "iyz", "izz"};
                for (int i = 0; i < 6; ++i)
                    if (!readNumber(inertia->Attribute(names[i]), values[i]))
                        return fail(error, context + ": <inertia> attribute '" + names[i] +
                                           "' is missing or not a number");

                osg::Matrixd tensor;
                for (int row = 0; row < 4; ++row)
                    for (int column = 0; column < 4; ++column)
                        tensor(row, column) = row == column ? 1.0 : 0.0;
                tensor(0, 0) = values[0];
                tensor(0, 1) = tensor(1, 0) = values[1];
                tensor(0, 2) = tensor(2, 0) = values[2];
                tensor(1, 1) = values[3];
                tensor(1, 2) = tensor(2, 1) = values[4];
                tensor(2, 2) = values[5];
                body.inertia = tensor;
                body.hasInertia = true;
            }
            return true;
        }

        bool parseBodies(const xml::XMLElement& root, std::vector<BodySettings>& bodies, std::string& error)
        {
            const xml::XMLElement* container = root.FirstChildElement("bodies");
            if (!container) return fail(error, "<bodies> is missing");

            for (const xml::XMLElement* element = container->FirstChildElement("body");
                 element; element = element->NextSiblingElement("body"))
            {
                BodySettings body;
                if (!parseBody(*element, body, error)) return false;
                bodies.push_back(std::move(body));
            }
            if (bodies.empty()) return fail(error, "<bodies> has no <body> elements");
            return true;
        }

        bool parseJoint(const xml::XMLElement& element, JointSettings& joint, std::string& error)
        {
            const char* parent = element.Attribute("parent");
            const char* child = element.Attribute("child");
            if (!parent || !*parent || !child || !*child)
                return fail(error, "<joint>: attributes 'parent' and 'child' are required");
            joint.parent = parent;
            joint.child = child;
            const std::string context = "joint '" + joint.parent + "' -> '" + joint.child + "'";

            const char* type = element.Attribute("type");
            if (!type) return fail(error, context + ": attribute 'type' is missing");
            if (!std::strcmp(type, "sixDof")) joint.type = JointType::SixDof;
            else if (!std::strcmp(type, "hinge")) joint.type = JointType::Hinge;
            else if (!std::strcmp(type, "swingTwist")) joint.type = JointType::SwingTwist;
            else return fail(error, context + ": unknown joint type '" + type + "'");

            if (const char* bend = element.Attribute("bend"))
            {
                if (!std::strcmp(bend, "forward")) joint.bend = HingeBend::Forward;
                else if (!std::strcmp(bend, "backward")) joint.bend = HingeBend::Backward;
                else return fail(error, context + ": unknown bend direction '" + bend + "'");
            }

            const xml::XMLElement* limits = element.FirstChildElement("limits");
            if (!limits) return fail(error, context + ": element <limits> is missing");
            const std::string where = context + "/<limits>";

            switch (joint.type)
            {
            case JointType::SixDof:
                return needAttribute(*limits, "flexionMin", joint.flexionMin, error, where) &&
                       needAttribute(*limits, "flexionMax", joint.flexionMax, error, where) &&
                       needAttribute(*limits, "lateralMin", joint.lateralMin, error, where) &&
                       needAttribute(*limits, "lateralMax", joint.lateralMax, error, where) &&
                       needAttribute(*limits, "twistMin", joint.twistMin, error, where) &&
                       needAttribute(*limits, "twistMax", joint.twistMax, error, where);
            case JointType::Hinge:
                return needAttribute(*limits, "min", joint.hingeMin, error, where) &&
                       needAttribute(*limits, "max", joint.hingeMax, error, where);
            case JointType::SwingTwist:
            default:
                return needAttribute(*limits, "swingHalfAngle", joint.swingHalfAngle, error, where) &&
                       needAttribute(*limits, "twistMin", joint.twistMin, error, where) &&
                       needAttribute(*limits, "twistMax", joint.twistMax, error, where);
            }
        }

        bool parseJoints(const xml::XMLElement& root, std::vector<JointSettings>& joints, std::string& error)
        {
            const xml::XMLElement* container = root.FirstChildElement("constraints");
            if (!container) return fail(error, "<constraints> is missing");

            for (const xml::XMLElement* element = container->FirstChildElement("joint");
                 element; element = element->NextSiblingElement("joint"))
            {
                JointSettings joint;
                if (!parseJoint(*element, joint, error)) return false;
                joints.push_back(std::move(joint));
            }
            return true;
        }

        bool parseSelfCollision(const xml::XMLElement& root, RagdollProfile& profile, std::string& error)
        {
            const xml::XMLElement* container = root.FirstChildElement("selfCollision");
            if (!container) return true;

            for (const xml::XMLElement* element = container->FirstChildElement("disableCollision");
                 element; element = element->NextSiblingElement("disableCollision"))
            {
                const char* a = element->Attribute("a");
                const char* b = element->Attribute("b");
                if (!a || !*a || !b || !*b)
                    return fail(error, "<disableCollision>: attributes 'a' and 'b' are required");
                profile.disabledCollisionPairs.emplace_back(a, b);
            }
            return true;
        }

        // --- Проверки и величины из bind pose (§ 11.3, § 10.4, § 10.7) -----------------

        bool validateBodies(RagdollProfile& profile, std::string& error)
        {
            const WorldSettings& world = profile.world;
            if (!(world.totalMass > 0.0)) return fail(error, "totalMass must be positive");
            if (profile.forward.length2() < 0.5 || profile.up.length2() < 0.5)
                return fail(error, "skeleton axes 'forward' and 'up' must be unit vectors");
            static_cast<void>(profile.forward.normalize());
            static_cast<void>(profile.up.normalize());
            if ((profile.forward ^ profile.up).length2() < 1.0e-6)
                return fail(error, "skeleton axes 'forward' and 'up' are parallel");

            if (!osg::isFinite(world.gravity)) return fail(error, "<gravity> is not finite");
            if (!(world.fixedTimestep > 0.0)) return fail(error, "<fixedTimestep> must be positive");
            if (world.substeps < 1) return fail(error, "<substeps> must be at least 1");
            if (world.maxStepsPerFrame < 1) return fail(error, "<maxStepsPerFrame> must be at least 1");
            if (!(world.maxMassRatio >= 1.0)) return fail(error, "<massStabilization> maxRatio must be at least 1");

            const StabilizationSettings& stabilization = world.stabilization;
            if (stabilization.linearSpeedThreshold < 0.0 || stabilization.angularSpeedThreshold < 0.0 ||
                stabilization.positionDeltaThreshold < 0.0 || stabilization.rotationDeltaThreshold < 0.0)
                return fail(error, "<stabilization> thresholds must not be negative");
            if (!(stabilization.confirmationTime > 0.0))
                return fail(error, "<stabilization> confirmationTime must be positive");
            if (!(stabilization.maxActiveTime > 0.0))
                return fail(error, "<stabilization> maxActiveTime must be positive");
            if (!std::isfinite(stabilization.killHeight))
                return fail(error, "<stabilization> killHeight is not finite");

            double massSum = 0.0;
            for (const BodySettings& body : profile.bodies)
            {
                const std::string context = "body '" + body.id + "'";
                if (!(body.mass > 0.0)) return fail(error, context + ": <mass> must be positive");
                if (!(body.friction >= 0.0)) return fail(error, context + ": <friction> must not be negative");
                if (!(body.restitution >= 0.0)) return fail(error, context + ": <restitution> must not be negative");
                if (!(body.linearDamping >= 0.0) || !(body.angularDamping >= 0.0))
                    return fail(error, context + ": <damping> must not be negative");
                if (!(body.maxLinearVelocity > 0.0) || !(body.maxAngularVelocity > 0.0))
                    return fail(error, context + ": maximum velocities must be positive");

                const osg::Vec3d& half = body.collider.halfExtents;
                switch (body.collider.type)
                {
                case ColliderType::Box:
                    if (!(half[0] > 0.0) || !(half[1] > 0.0) || !(half[2] > 0.0))
                        return fail(error, context + ": box halfExtents must be positive");
                    break;
                case ColliderType::Sphere:
                case ColliderType::Capsule:
                    if (!(body.collider.radius > 0.0))
                        return fail(error, context + ": collider radius must be positive");
                    break;
                }
                if (body.collider.type == ColliderType::Capsule && body.collider.position.length2() > 0.0)
                    return fail(error, context + ": a capsule has no position, it is centered on the segment");

                if (body.hasInertia &&
                    (!(body.inertia(0, 0) > 0.0) || !(body.inertia(1, 1) > 0.0) || !(body.inertia(2, 2) > 0.0)))
                    return fail(error, context + ": diagonal inertia moments must be positive");
                massSum += body.mass;
            }

            // Сумма масс проверяется до коррекции отношения масс.
            if (std::abs(massSum - world.totalMass) > totalMassTolerance * world.totalMass)
                return fail(error, "the sum of body masses " + show(massSum) + " kg differs from totalMass " +
                                   show(world.totalMass) + " kg by more than 0.1 %");
            return true;
        }

        bool validateJoints(RagdollProfile& profile, std::string& error)
        {
            for (const JointSettings& joint : profile.joints)
            {
                const std::string context = "joint '" + joint.parent + "' -> '" + joint.child + "'";
                const size_t parent = profile.bodyIndex(joint.parent);
                const size_t child = profile.bodyIndex(joint.child);
                if (parent == npos || child == npos || parent == child)
                    return fail(error, context + ": parent and child must be two different body ids");

                // Пределы задаются от bind pose и должны содержать нуль (§ 12.3).
                const auto range = [&](const char* name, double low, double high)
                {
                    const bool ok = low >= -180.0 && low <= 0.0 && high <= 180.0 && high >= 0.0;
                    if (!ok) fail(error, context + ": limits of '" + name + "' must satisfy -180 <= min <= 0 <= max <= 180");
                    return ok;
                };

                switch (joint.type)
                {
                case JointType::SixDof:
                    if (!range("flexion", joint.flexionMin, joint.flexionMax)) return false;
                    if (!range("lateral", joint.lateralMin, joint.lateralMax)) return false;
                    if (!range("twist", joint.twistMin, joint.twistMax)) return false;
                    break;
                case JointType::Hinge:
                    if (!range("hinge", joint.hingeMin, joint.hingeMax)) return false;
                    break;
                case JointType::SwingTwist:
                    if (!(joint.swingHalfAngle > 0.0) || !(joint.swingHalfAngle <= 180.0))
                        return fail(error, context + ": swingHalfAngle must be in (0, 180]");
                    if (!range("twist", joint.twistMin, joint.twistMax)) return false;
                    break;
                }
            }

            for (const auto& pair : profile.disabledCollisionPairs)
                if (profile.bodyIndex(pair.first) == npos || profile.bodyIndex(pair.second) == npos ||
                    pair.first == pair.second)
                    return fail(error, "<disableCollision>: '" + pair.first + "' and '" + pair.second +
                                       "' must be two different body ids");
            return true;
        }

        bool deriveFromBindPose(RagdollProfile& profile, const SkeletonAdapter& skeleton, std::string& error)
        {
            // Источник значений --- bind pose, зафиксированная адаптером при создании.
            // Текущая поза скелета не важна: профиль можно загрузить и после того,
            // как Ragdoll или источник позы записали в скелет другую позу.
            BodyTransform bind;
            double minY = std::numeric_limits<double>::infinity();
            double maxY = -std::numeric_limits<double>::infinity();
            for (uint32_t bone = 0; bone < skeleton.boneCount(); ++bone)
            {
                if (!skeleton.bindBoneTransform(bone, bind))
                    return fail(error, "cannot read bone transforms of the skeleton");
                minY = std::min(minY, bind.position[1]);
                maxY = std::max(maxY, bind.position[1]);
            }

            // Метаданным COLLADA доверять нельзя (§ 2.3): проверка правдоподобия размеров.
            if (!(maxY - minY >= minHeight) || !(maxY - minY <= maxHeight))
                return fail(error, "skeleton height " + show(maxY - minY) +
                                   " m is outside the plausible range 1..2.5 m: the profile does not match the skeleton scale");

            SkeletonMapping mapping;
            if (!SkeletonMapping::build(skeleton.skeleton(), profile, mapping, error)) return false;

            // Рамки тел, длины сегментов и центры масс (§ 10.4).
            for (size_t index = 0; index < profile.bodies.size(); ++index)
            {
                BodySettings& body = profile.bodies[index];
                const auto bodyId = static_cast<RagdollBodyId>(index);
                const std::string context = "body '" + body.id + "'";

                BodyTransform driver;
                BodyTransform tip;
                if (!skeleton.bindBoneTransform(mapping.driverBone(bodyId), driver) ||
                    !skeleton.bindBoneTransform(mapping.tipBone(bodyId), tip))
                    return fail(error, context + ": driver or tip bone is not in the skeleton");
                const osg::Vec3d segment = tip.position - driver.position;
                const double length = segment.length();
                if (!(length > minimumSegmentLength))
                    return fail(error, context + ": segment from '" + body.driver + "' to '" + body.tip + "' is degenerate");

                body.segment = segment / length;
                body.segmentLength = length;
                const AnatomicalAxes axes = PoseConverter::jointAxes(body.segment, profile.forward, profile.up);
                if (body.frame == BodyFrame::Segment &&
                    (axes.segment.length2() < 0.5 || axes.flexion.length2() < 0.5))
                    return fail(error, context + ": the segment frame is undefined for the segment direction");
                body.boneToBody = PoseConverter::boneToBody(body.frame, driver.orientation, body.segment,
                                                            profile.forward, profile.up);
                if (!osg::isValid(body.boneToBody))
                    return fail(error, context + ": the body frame is undefined for the axes of the profile");

                // Центр масс — центр коллайдера; капсула занимает весь сегмент.
                if (body.collider.type == ColliderType::Capsule)
                {
                    if (length < 2.0 * body.collider.radius)
                        return fail(error, context + ": segment length " + show(length) +
                                           " m is less than the capsule diameter " + show(2.0 * body.collider.radius) + " m");
                    body.centerOfMass = osg::Vec3d(0.0, 0.5 * length, 0.0);
                }
                else
                {
                    body.centerOfMass = body.collider.position;
                }

                // Мировое преобразование рамки тела в bind pose (§ 10.4, § 13.3):
                // q_world_body = boneToBody^-1 * q_world_bone --- в записи osgMath,
                // где применяется сначала левый сомножитель: сначала обратная рамка тела,
                // затем ориентация кости. То же значение даёт SkeletonAdapter::readPose()
                // для bind pose (см. bodyTransform в skeletonAdapter.cpp).
                BodyTransform frame;
                frame.position = driver.position;
                frame.orientation = body.boneToBody.conj() * driver.orientation;
                osg::normalize(frame.orientation);
                profile.bindPose.push_back(frame);
            }

            // Анатомические оси суставов (§ 10.7).
            for (JointSettings& joint : profile.joints)
            {
                const std::string context = "joint '" + joint.parent + "' -> '" + joint.child + "'";
                const BodySettings& child = profile.bodies[profile.bodyIndex(joint.child)];
                const AnatomicalAxes axes = PoseConverter::jointAxes(child.segment, profile.forward, profile.up);
                joint.segment = axes.segment;
                joint.lateralAxis = osg::Vec3d();
                if (joint.type == JointType::Hinge)
                {
                    // Ось шарнира --- по направлению родительского сегмента.
                    const BodySettings& parent = profile.bodies[profile.bodyIndex(joint.parent)];
                    joint.flexionAxis = PoseConverter::hingeAxis(parent.segment, profile.forward, joint.bend);
                }
                else
                {
                    joint.flexionAxis = axes.flexion;
                }
                if (joint.type == JointType::SixDof) joint.lateralAxis = axes.lateral;

                const bool lateralMissing = joint.type == JointType::SixDof && joint.lateralAxis.length2() < 0.5;
                if (joint.segment.length2() < 0.5 || joint.flexionAxis.length2() < 0.5 || lateralMissing)
                    return fail(error, context + ": the anatomical axes are undefined for the segment directions");
            }
            return true;
        }

        // Повышает массу более лёгкого тела соединения, если отношение масс превышает
        // maxMassRatio (§ 11.3); коррекции и итоговая масса записываются в отчёт.
        void correctMasses(RagdollProfile& profile, std::string& report)
        {
            const double ratio = profile.world.maxMassRatio;
            bool changed = true;
            for (size_t iteration = 0; changed && iteration <= profile.bodies.size(); ++iteration)
            {
                changed = false;
                for (const JointSettings& joint : profile.joints)
                {
                    const size_t a = profile.bodyIndex(joint.parent);
                    const size_t b = profile.bodyIndex(joint.child);
                    const size_t heavy = profile.bodies[a].mass >= profile.bodies[b].mass ? a : b;
                    const size_t light = heavy == a ? b : a;
                    if (profile.bodies[heavy].mass / profile.bodies[light].mass <= ratio) continue;

                    const double raised = profile.bodies[heavy].mass / ratio * (1.0 + 1.0e-9);
                    report += "mass of body '" + profile.bodies[light].id + "' raised from " +
                              show(profile.bodies[light].mass) + " to " + show(raised) + " kg: ratio to '" +
                              profile.bodies[heavy].id + "' exceeds " + show(ratio) + "\n";
                    profile.bodies[light].mass = raised;
                    changed = true;
                }
            }

            double total = 0.0;
            for (const BodySettings& body : profile.bodies) total += body.mass;
            report += "total mass after correction: " + show(total) + " kg\n";
        }

        // === Загрузка профиля из JSON — дубль XML-разбора выше ==============
        // Поля и проверки те же; числа и векторы берутся из JSON-значений, а не
        // из текста атрибутов. Валидация (validateBodies, validateJoints,
        // deriveFromBindPose, correctMasses) от формата не зависит и
        // переиспользуется. Схема JSON повторяет XML: ragdollProfile >
        // skeleton/world/bodies/constraints/selfCollision.

        using Json = nlohmann::json;

        // Объект по ключу; nullptr, если ключа нет или значение не объект.
        const Json* jsonObject(const Json& parent, const char* key)
        {
            if (!parent.is_object()) return nullptr;
            const auto found = parent.find(key);
            if (found == parent.end() || !found->is_object()) return nullptr;
            return &*found;
        }

        bool jsonHasKey(const Json& object, const char* key)
        {
            return object.is_object() && object.find(key) != object.end();
        }

        // Обязательное число.
        bool jsonNeedNumber(const Json& object, const char* key, double& value,
                            std::string& error, const std::string& context)
        {
            const auto found = object.find(key);
            if (found == object.end() || !found->is_number())
                return fail(error, context + ": '" + key + "' is missing or not a number");
            value = found->get<double>();
            return true;
        }

        // Обязательное целое.
        bool jsonNeedInt(const Json& object, const char* key, int& value,
                         std::string& error, const std::string& context)
        {
            const auto found = object.find(key);
            if (found == object.end() || !found->is_number_integer())
                return fail(error, context + ": '" + key + "' is missing or not an integer");
            value = found->get<int>();
            return true;
        }

        // Обязательная непустая строка.
        bool jsonNeedString(const Json& object, const char* key, std::string& value,
                            std::string& error, const std::string& context)
        {
            const auto found = object.find(key);
            if (found == object.end() || !found->is_string() || found->get<std::string>().empty())
                return fail(error, context + ": '" + key + "' is missing");
            value = found->get<std::string>();
            return true;
        }

        // Вектор из трёх чисел по ключу.
        bool jsonVector(const Json& object, const char* key, osg::Vec3d& value,
                        std::string& error, const std::string& context)
        {
            const auto found = object.find(key);
            if (found == object.end() || !found->is_array() || found->size() != 3)
                return fail(error, context + ": '" + key +
                               "' is missing or not a vector of three numbers");
            double c[3]{};
            for (size_t i = 0; i < 3; ++i)
                if ((*found)[i].is_number()) c[i] = (*found)[i].get<double>();
                else return fail(error, context + ": '" + key +
                                    "' is not a vector of three numbers");
            value = osg::Vec3d(c[0], c[1], c[2]);
            return true;
        }

        bool parseRootJson(const Json& root, RagdollProfile& profile, std::string& error)
        {
            int version = 0;
            if (!jsonNeedInt(root, "version", version, error, "<ragdollProfile>"))
                return false;
            profile.version = version;
            if (version != RagdollProfile::formatVersion)
                return fail(error, "<ragdollProfile>: version " + std::to_string(version) +
                                   " is not supported, expected " +
                                   std::to_string(RagdollProfile::formatVersion));

            const auto status = root.find("status");
            if (status != root.end() && status->is_string())
                profile.status = status->get<std::string>();
            if (!jsonNeedNumber(root, "totalMass", profile.world.totalMass, error, "<ragdollProfile>"))
                return false;

            if (const Json* skeleton = jsonObject(root, "skeleton"))
            {
                const auto source = skeleton->find("source");
                if (source != skeleton->end() && source->is_string())
                    profile.source = source->get<std::string>();
                if (jsonHasKey(*skeleton, "forward") &&
                    !jsonVector(*skeleton, "forward", profile.forward, error, "<skeleton>"))
                    return false;
                if (jsonHasKey(*skeleton, "up") &&
                    !jsonVector(*skeleton, "up", profile.up, error, "<skeleton>"))
                    return false;
            }
            return true;
        }

        bool parseWorldJson(const Json& root, WorldSettings& world, std::string& error)
        {
            const Json* element = jsonObject(root, "world");
            if (!element) return fail(error, "<world> is missing");
            const std::string context = "<world>";

            if (jsonHasKey(*element, "gravity") &&
                !jsonVector(*element, "gravity", world.gravity, error, context))
                return false;
            if (jsonHasKey(*element, "fixedTimestep") &&
                !jsonNeedNumber(*element, "fixedTimestep", world.fixedTimestep, error, context))
                return false;
            if (jsonHasKey(*element, "substeps") &&
                !jsonNeedInt(*element, "substeps", world.substeps, error, context))
                return false;
            if (jsonHasKey(*element, "maxStepsPerFrame") &&
                !jsonNeedInt(*element, "maxStepsPerFrame", world.maxStepsPerFrame, error, context))
                return false;

            if (const Json* stabilization = jsonObject(*element, "stabilization"))
            {
                StabilizationSettings& settings = world.stabilization;
                const std::string where = context + "/<stabilization>";
                if (!jsonNeedNumber(*stabilization, "linearSpeedThreshold", settings.linearSpeedThreshold, error, where)) return false;
                if (!jsonNeedNumber(*stabilization, "angularSpeedThreshold", settings.angularSpeedThreshold, error, where)) return false;
                if (!jsonNeedNumber(*stabilization, "positionDeltaThreshold", settings.positionDeltaThreshold, error, where)) return false;
                if (!jsonNeedNumber(*stabilization, "rotationDeltaThreshold", settings.rotationDeltaThreshold, error, where)) return false;
                if (!jsonNeedNumber(*stabilization, "confirmationTime", settings.confirmationTime, error, where)) return false;
                if (!jsonNeedNumber(*stabilization, "maxActiveTime", settings.maxActiveTime, error, where)) return false;
                if (!jsonNeedNumber(*stabilization, "killHeight", settings.killHeight, error, where)) return false;
            }

            if (const Json* mass = jsonObject(*element, "massStabilization"))
            {
                const std::string where = context + "/<massStabilization>";
                if (jsonHasKey(*mass, "maxRatio"))
                {
                    double value = 0.0;
                    if (!jsonNeedNumber(*mass, "maxRatio", value, error, where)) return false;
                    world.maxMassRatio = value;
                }
                const auto enabled = mass->find("enabled");
                if (enabled != mass->end())
                {
                    if (!enabled->is_boolean())
                        return fail(error, where + ": 'enabled' must be true or false");
                    world.massStabilizationEnabled = enabled->get<bool>();
                }
            }
            return true;
        }

        bool parseBodyJson(const Json& element, BodySettings& body, std::string& error)
        {
            std::string id;
            if (!jsonNeedString(element, "id", id, error, "<body>"))
                return false;

            std::string driver;
            std::string tip;
            if (!jsonNeedString(element, "driver", driver, error, "body '" + id + "'"))
                return false;
            if (!jsonNeedString(element, "tip", tip, error, "body '" + id + "'"))
                return false;

            body.id = id;
            body.driver = driver;
            body.tip = tip;
            const std::string context = "body '" + body.id + "'";

            const auto frame = element.find("frame");
            if (frame != element.end())
            {
                if (!frame->is_string())
                    return fail(error, context + ": 'frame' is not a string");
                const std::string frameValue = frame->get<std::string>();
                if (frameValue == "segment") body.frame = BodyFrame::Segment;
                else if (frameValue == "bindWorld") body.frame = BodyFrame::BindWorld;
                else return fail(error, context + ": unknown frame '" + frameValue + "'");
            }

            if (!jsonNeedNumber(element, "mass", body.mass, error, context)) return false;

            const Json* collider = jsonObject(element, "collider");
            if (!collider) return fail(error, context + ": element <collider> is missing");
            const std::string colliderContext = context + "/<collider>";

            std::string type;
            if (!jsonNeedString(*collider, "type", type, error, colliderContext)) return false;
            if (type == "box")
            {
                body.collider.type = ColliderType::Box;
                if (!jsonVector(*collider, "halfExtents", body.collider.halfExtents, error, colliderContext))
                    return false;
            }
            else if (type == "sphere") body.collider.type = ColliderType::Sphere;
            else if (type == "capsule") body.collider.type = ColliderType::Capsule;
            else return fail(error, context + ": unknown collider type '" + type + "'");

            if (body.collider.type != ColliderType::Box &&
                !jsonNeedNumber(*collider, "radius", body.collider.radius, error, colliderContext))
                return false;
            if (jsonHasKey(*collider, "position") &&
                !jsonVector(*collider, "position", body.collider.position, error, colliderContext))
                return false;

            // Необязательные параметры; отсутствующие остаются по умолчанию.
            if (jsonHasKey(element, "friction") &&
                !jsonNeedNumber(element, "friction", body.friction, error, context)) return false;
            if (jsonHasKey(element, "restitution") &&
                !jsonNeedNumber(element, "restitution", body.restitution, error, context)) return false;
            if (jsonHasKey(element, "maxLinearVelocity") &&
                !jsonNeedNumber(element, "maxLinearVelocity", body.maxLinearVelocity, error, context)) return false;
            if (jsonHasKey(element, "maxAngularVelocity") &&
                !jsonNeedNumber(element, "maxAngularVelocity", body.maxAngularVelocity, error, context)) return false;

            if (const Json* damping = jsonObject(element, "damping"))
            {
                if (jsonHasKey(*damping, "linear"))
                {
                    double value = 0.0;
                    if (!jsonNeedNumber(*damping, "linear", value, error, context)) return false;
                    body.linearDamping = value;
                }
                if (jsonHasKey(*damping, "angular"))
                {
                    double value = 0.0;
                    if (!jsonNeedNumber(*damping, "angular", value, error, context)) return false;
                    body.angularDamping = value;
                }
            }

            // Явный тензор инерции: переопределение вычисленного движком.
            if (const Json* inertia = jsonObject(element, "inertia"))
            {
                double values[6]{};
                const char* names[6] = {"ixx", "ixy", "ixz", "iyy", "iyz", "izz"};
                for (int i = 0; i < 6; ++i)
                    if (!jsonNeedNumber(*inertia, names[i], values[i], error, context))
                        return false;

                osg::Matrixd tensor;
                for (int row = 0; row < 4; ++row)
                    for (int column = 0; column < 4; ++column)
                        tensor(row, column) = row == column ? 1.0 : 0.0;
                tensor(0, 0) = values[0];
                tensor(0, 1) = tensor(1, 0) = values[1];
                tensor(0, 2) = tensor(2, 0) = values[2];
                tensor(1, 1) = values[3];
                tensor(1, 2) = tensor(2, 1) = values[4];
                tensor(2, 2) = values[5];
                body.inertia = tensor;
                body.hasInertia = true;
            }
            return true;
        }

        bool parseBodiesJson(const Json& root, std::vector<BodySettings>& bodies, std::string& error)
        {
            const auto container = root.find("bodies");
            if (container == root.end() || !container->is_array())
                return fail(error, "<bodies> is missing");

            for (const Json& element : *container)
            {
                BodySettings body;
                if (!parseBodyJson(element, body, error)) return false;
                bodies.push_back(std::move(body));
            }
            if (bodies.empty()) return fail(error, "<bodies> has no <body> elements");
            return true;
        }

        bool parseJointJson(const Json& element, JointSettings& joint, std::string& error)
        {
            std::string parent;
            std::string child;
            if (!jsonNeedString(element, "parent", parent, error, "<joint>"))
                return false;
            if (!jsonNeedString(element, "child", child, error, "<joint>"))
                return false;
            joint.parent = parent;
            joint.child = child;
            const std::string context = "joint '" + joint.parent + "' -> '" + joint.child + "'";

            std::string type;
            if (!jsonNeedString(element, "type", type, error, context)) return false;
            if (type == "sixDof") joint.type = JointType::SixDof;
            else if (type == "hinge") joint.type = JointType::Hinge;
            else if (type == "swingTwist") joint.type = JointType::SwingTwist;
            else return fail(error, context + ": unknown joint type '" + type + "'");

            const auto bend = element.find("bend");
            if (bend != element.end())
            {
                if (!bend->is_string())
                    return fail(error, context + ": 'bend' is not a string");
                const std::string bendValue = bend->get<std::string>();
                if (bendValue == "forward") joint.bend = HingeBend::Forward;
                else if (bendValue == "backward") joint.bend = HingeBend::Backward;
                else return fail(error, context + ": unknown bend direction '" + bendValue + "'");
            }

            const Json* limits = jsonObject(element, "limits");
            if (!limits) return fail(error, context + ": element <limits> is missing");
            const std::string where = context + "/<limits>";

            switch (joint.type)
            {
            case JointType::SixDof:
                return jsonNeedNumber(*limits, "flexionMin", joint.flexionMin, error, where) &&
                       jsonNeedNumber(*limits, "flexionMax", joint.flexionMax, error, where) &&
                       jsonNeedNumber(*limits, "lateralMin", joint.lateralMin, error, where) &&
                       jsonNeedNumber(*limits, "lateralMax", joint.lateralMax, error, where) &&
                       jsonNeedNumber(*limits, "twistMin", joint.twistMin, error, where) &&
                       jsonNeedNumber(*limits, "twistMax", joint.twistMax, error, where);
            case JointType::Hinge:
                return jsonNeedNumber(*limits, "min", joint.hingeMin, error, where) &&
                       jsonNeedNumber(*limits, "max", joint.hingeMax, error, where);
            case JointType::SwingTwist:
            default:
                return jsonNeedNumber(*limits, "swingHalfAngle", joint.swingHalfAngle, error, where) &&
                       jsonNeedNumber(*limits, "twistMin", joint.twistMin, error, where) &&
                       jsonNeedNumber(*limits, "twistMax", joint.twistMax, error, where);
            }
        }

        bool parseJointsJson(const Json& root, std::vector<JointSettings>& joints, std::string& error)
        {
            const auto container = root.find("constraints");
            if (container == root.end() || !container->is_array())
                return fail(error, "<constraints> is missing");

            for (const Json& element : *container)
            {
                JointSettings joint;
                if (!parseJointJson(element, joint, error)) return false;
                joints.push_back(std::move(joint));
            }
            return true;
        }

        bool parseSelfCollisionJson(const Json& root, RagdollProfile& profile, std::string& error)
        {
            const auto container = root.find("selfCollision");
            if (container == root.end()) return true;   // Необязательный раздел.
            if (!container->is_array())
                return fail(error, "<selfCollision> is missing");

            for (const Json& element : *container)
            {
                std::string a;
                std::string b;
                if (!jsonNeedString(element, "a", a, error, "<disableCollision>"))
                    return false;
                if (!jsonNeedString(element, "b", b, error, "<disableCollision>"))
                    return false;
                profile.disabledCollisionPairs.emplace_back(a, b);
            }
            return true;
        }
    }

    bool loadRagdollProfile(const std::string& path, const SkeletonAdapter& skeleton,
                            RagdollProfile& profile, std::string& error, std::string* report)
    {
        error.clear();

        xml::XMLDocument document;
        if (document.LoadFile(path.c_str()) != xml::XML_SUCCESS)
        {
            error = "loadRagdollProfile: cannot read '" + path + "'";
            return false;
        }

        const xml::XMLElement* root = document.FirstChildElement("ragdollProfile");
        RagdollProfile loaded;
        std::string message;
        std::string reportText;
        bool ok = false;
        if (root == nullptr) message = "<ragdollProfile>: root element is missing";
        else ok = parseRoot(*root, loaded, message) &&
                 parseWorld(*root, loaded.world, message) &&
                 parseBodies(*root, loaded.bodies, message) &&
                 parseJoints(*root, loaded.joints, message) &&
                 parseSelfCollision(*root, loaded, message) &&
                 validateBodies(loaded, message) &&
                 validateJoints(loaded, message) &&
                 deriveFromBindPose(loaded, skeleton, message);

        if (ok && loaded.world.massStabilizationEnabled) correctMasses(loaded, reportText);

        if (!ok)
        {
            error = "loadRagdollProfile: " + message;
            return false;
        }

        if (report) *report = reportText;
        profile = std::move(loaded);
        return true;
    }

    bool loadRagdollProfileJson(const std::string& path, const SkeletonAdapter& skeleton,
                                RagdollProfile& profile, std::string& error, std::string* report)
    {
        error.clear();

        std::ifstream input(path, std::ios::binary);
        if (!input)
        {
            error = "loadRagdollProfileJson: cannot read '" + path + "'";
            return false;
        }

        nlohmann::json document;
        try
        {
            document = nlohmann::json::parse(input);
        }
        catch (const nlohmann::json::exception&)
        {
            error = "loadRagdollProfileJson: cannot parse '" + path + "'";
            return false;
        }

        const nlohmann::json* root = nullptr;
        if (document.is_object())
        {
            const auto found = document.find("ragdollProfile");
            if (found != document.end() && found->is_object()) root = &*found;
        }
        if (root == nullptr)
        {
            error = "loadRagdollProfileJson: <ragdollProfile>: root element is missing";
            return false;
        }

        RagdollProfile loaded;
        std::string message;
        std::string reportText;
        bool ok = parseRootJson(*root, loaded, message) &&
                 parseWorldJson(*root, loaded.world, message) &&
                 parseBodiesJson(*root, loaded.bodies, message) &&
                 parseJointsJson(*root, loaded.joints, message) &&
                 parseSelfCollisionJson(*root, loaded, message) &&
                 validateBodies(loaded, message) &&
                 validateJoints(loaded, message) &&
                 deriveFromBindPose(loaded, skeleton, message);

        if (ok && loaded.world.massStabilizationEnabled) correctMasses(loaded, reportText);

        if (!ok)
        {
            error = "loadRagdollProfileJson: " + message;
            return false;
        }

        if (report) *report = reportText;
        profile = std::move(loaded);
        return true;
    }
} // namespace ragdoll
