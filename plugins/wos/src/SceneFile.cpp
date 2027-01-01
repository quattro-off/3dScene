#include "wos/SceneFile.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <tinyxml2.h>

#include "wos/ObjectFactory.h"

namespace wos
{
    namespace
    {
        // --- Числы ---------------------------------------------------------------------

        // Кратчайшая запись, читающаяся обратно в то же double.
        std::string formatDouble(double value)
        {
            char buffer[64];
            const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value);
            return std::string(buffer, result.ptr);
        }

        bool parseDouble(std::string_view text, double& out)
        {
            while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
                text.remove_prefix(1);
            while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
                text.remove_suffix(1);
            if (text.empty())
                return false;

            const char* first = text.data();
            const char* last = first + text.size();
            const std::from_chars_result result = std::from_chars(first, last, out);
            return result.ec == std::errc() && result.ptr == last;
        }

        bool parseUInt64(std::string_view text, uint64_t& out)
        {
            while (!text.empty() && text.front() == ' ')
                text.remove_prefix(1);
            while (!text.empty() && text.back() == ' ')
                text.remove_suffix(1);
            if (text.empty())
                return false;

            const char* first = text.data();
            const char* last = first + text.size();
            const std::from_chars_result result = std::from_chars(first, last, out);
            return result.ec == std::errc() && result.ptr == last;
        }

        bool parseBool(const char* text, bool& out)
        {
            if (text == nullptr)
                return false;
            const std::string_view value(text);
            if (value == "true" || value == "1")
                out = true;
            else if (value == "false" || value == "0")
                out = false;
            else
                return false;
            return true;
        }

        // --- Векторы и кватернионы: компоненты через пробел ---------------------------

        bool parseComponents(const char* text, double* out, size_t count)
        {
            if (text == nullptr)
                return false;
            const std::string_view all(text);
            size_t position = 0;
            for (size_t component = 0; component < count; ++component)
            {
                const size_t start = all.find_first_not_of(' ', position);
                if (start == std::string_view::npos)
                    return false;
                const size_t end = all.find(' ', start);
                const size_t length = end == std::string_view::npos ? end : end - start;
                if (!parseDouble(all.substr(start, length), out[component]))
                    return false;
                position = end;
            }
            return true;
        }

        std::string formatVec3(const osg::Vec3d& v)
        {
            return formatDouble(v.x) + " " + formatDouble(v.y) + " " + formatDouble(v.z);
        }

        bool parseVec3(const char* text, osg::Vec3d& out)
        {
            double c[3] = {0.0, 0.0, 0.0};
            if (!parseComponents(text, c, 3))
                return false;
            out = osg::Vec3d(c[0], c[1], c[2]);
            return true;
        }

        std::string formatQuat(const osg::Quatd& q)
        {
            return formatDouble(q.x()) + " " + formatDouble(q.y()) + " " + formatDouble(q.z()) + " "
                 + formatDouble(q.w());
        }

        bool parseQuat(const char* text, osg::Quatd& out)
        {
            double c[4] = {0.0, 0.0, 0.0, 1.0};
            if (!parseComponents(text, c, 4))
                return false;
            out = osg::Quatd(c[0], c[1], c[2], c[3]);
            return true;
        }

        // --- Чтение атрибутов с контекстом ---------------------------------------------

        struct Reader
        {
            std::string origin;
            Error error;

            bool fail(const tinyxml2::XMLElement& element, const std::string& message)
            {
                error = Error(ErrorCode::BadFormat,
                              origin + "(" + std::to_string(element.GetLineNum()) + "): " + message);
                return false;
            }

            bool failDocument(const std::string& message)
            {
                error = Error(ErrorCode::BadFormat, origin + ": " + message);
                return false;
            }

            bool text(const tinyxml2::XMLElement& element, const char* name, std::string& out)
            {
                const char* value = element.Attribute(name);
                if (value == nullptr)
                    return fail(element, std::string("нет атрибута ") + name);
                out = value;
                return true;
            }

            bool number(const tinyxml2::XMLElement& element, const char* name, double& out)
            {
                const char* value = element.Attribute(name);
                if (value == nullptr)
                    return fail(element, std::string("нет атрибута ") + name);
                if (!parseDouble(value, out))
                    return fail(element, std::string("атрибут ") + name + " — не число: «" + value + "»");
                return true;
            }

            // Необязательный атрибут: отсутствует — fallback.
            bool number(const tinyxml2::XMLElement& element, const char* name, double& out, double fallback)
            {
                const char* value = element.Attribute(name);
                if (value == nullptr)
                {
                    out = fallback;
                    return true;
                }
                if (!parseDouble(value, out))
                    return fail(element, std::string("атрибут ") + name + " — не число: «" + value + "»");
                return true;
            }

            bool flag(const tinyxml2::XMLElement& element, const char* name, bool& out, bool fallback)
            {
                const char* value = element.Attribute(name);
                if (value == nullptr)
                {
                    out = fallback;
                    return true;
                }
                if (!parseBool(value, out))
                    return fail(element, std::string("атрибут ") + name + " — не true/false: «" + value + "»");
                return true;
            }

            template <typename Enum, typename Parse>
            bool enumValue(const tinyxml2::XMLElement& element, const char* name, Enum& out, Parse parse)
            {
                std::string value;
                if (!text(element, name, value))
                    return false;
                if (!parse(value, out))
                    return fail(element, std::string("атрибут ") + name + " — неизвестное значение «" + value + "»");
                return true;
            }
        };

        // --- Элементы -------------------------------------------------------------------

        bool readTransform(Reader& reader, const tinyxml2::XMLElement& element, Transform& out)
        {
            const char* position = element.Attribute("position");
            const char* rotation = element.Attribute("rotation");
            const char* scale = element.Attribute("scale");
            if (position != nullptr && !parseVec3(position, out.position))
                return reader.fail(element, "position — ожидается «x y z»");
            if (rotation != nullptr && !parseQuat(rotation, out.rotation))
                return reader.fail(element, "rotation — ожидается «x y z w»");
            if (scale != nullptr && !parseVec3(scale, out.scale))
                return reader.fail(element, "scale — ожидается «x y z»");
            return true;
        }

        bool readCollision(Reader& reader, const tinyxml2::XMLElement& element, CollisionShape& out)
        {
            CollisionShapeType type = CollisionShapeType::Box;
            if (!reader.enumValue(element, "shape", type, parseCollisionShapeType))
                return false;

            osg::Vec3d offset;
            osg::Quatd rotation;
            if (element.Attribute("offset") != nullptr
                && !parseVec3(element.Attribute("offset"), offset))
                return reader.fail(element, "offset — ожидается «x y z»");
            if (element.Attribute("rotation") != nullptr
                && !parseQuat(element.Attribute("rotation"), rotation))
                return reader.fail(element, "rotation — ожидается «x y z w»");

            switch (type)
            {
            case CollisionShapeType::Box:
            {
                osg::Vec3d extents;
                const char* halfExtents = element.Attribute("halfExtents");
                if (halfExtents == nullptr)
                    return reader.fail(element, "нет атрибута halfExtents");
                if (!parseVec3(halfExtents, extents))
                    return reader.fail(element, "halfExtents — ожидается «x y z»");
                out = CollisionShape::box(extents, offset);
                break;
            }
            case CollisionShapeType::Sphere:
            {
                double radius = 0.0;
                if (!reader.number(element, "radius", radius))
                    return false;
                out = CollisionShape::sphere(radius, offset);
                break;
            }
            case CollisionShapeType::Capsule:
            {
                double radius = 0.0;
                double halfHeight = 0.0;
                if (!reader.number(element, "radius", radius)
                    || !reader.number(element, "halfHeight", halfHeight))
                    return false;
                out = CollisionShape::capsule(halfHeight, radius, offset);
                break;
            }
            }
            out.rotation = rotation;
            return true;
        }

        bool readCharacter(Reader& reader, const tinyxml2::XMLElement& element, CharacterState& out)
        {
            if (!reader.number(element, "maxHealth", out.maxHealth)
                || !reader.number(element, "health", out.health)
                || !reader.enumValue(element, "deathPolicy", out.deathPolicy, parseDeathPolicy)
                || !reader.enumValue(element, "controller", out.controllerKind, parseControllerKind))
                return false;
            out.life = out.health > 0.0 ? LifeState::Alive : LifeState::Dead;

            const char* model = element.Attribute("model");
            if (model != nullptr)
                out.model = model;
            const char* skeleton = element.Attribute("skeleton");
            if (skeleton != nullptr)
                out.skeleton = skeleton;

            if (const tinyxml2::XMLElement* controller = element.FirstChildElement("controller"))
            {
                if (!reader.number(*controller, "heading", out.controller.heading, 0.0)
                    || !reader.number(*controller, "time", out.controller.time, 0.0))
                    return false;
            }
            if (const tinyxml2::XMLElement* animation = element.FirstChildElement("animation"))
            {
                const char* clip = animation->Attribute("clip");
                out.animation.clip = clip != nullptr ? clip : "";
                const char* skeletonFile = animation->Attribute("skeleton");
                out.animation.skeleton = skeletonFile != nullptr ? skeletonFile : "";
                if (!reader.number(*animation, "time", out.animation.time, 0.0)
                    || !reader.flag(*animation, "playing", out.animation.playing, false)
                    || !reader.flag(*animation, "active", out.animation.active, false))
                    return false;
            }
            if (const tinyxml2::XMLElement* ragdoll = element.FirstChildElement("ragdoll"))
            {
                const char* profile = ragdoll->Attribute("profile");
                out.ragdoll.profile = profile != nullptr ? profile : "";
                if (!reader.flag(*ragdoll, "active", out.ragdoll.active, false))
                    return false;
            }
            return true;
        }

        bool readPhysical(Reader& reader, const tinyxml2::XMLElement& element, PhysicalAssetState& out)
        {
            PhysicsComponent& physics = out.physics;
            if (!reader.number(element, "mass", physics.mass)
                || !reader.number(element, "friction", physics.friction, physics.friction)
                || !reader.number(element, "restitution", physics.restitution, physics.restitution)
                || !reader.number(element, "linearDamping", physics.linearDamping, physics.linearDamping)
                || !reader.number(element, "angularDamping", physics.angularDamping, physics.angularDamping)
                || !reader.number(element, "maxDurability", out.durability.maxDurability)
                || !reader.number(element, "durability", out.durability.currentDurability))
                return false;

            const tinyxml2::XMLElement* collision = element.FirstChildElement("collision");
            if (collision == nullptr)
                return reader.fail(element, "ожидается элемент <collision>");
            if (!readCollision(reader, *collision, out.collision))
                return false;

            // Динамика (Engine_Logic § 7.2): скорости, нужные для продолжения.
            if (const tinyxml2::XMLElement* motion = element.FirstChildElement("motion"))
            {
                const char* linear = motion->Attribute("linear");
                const char* angular = motion->Attribute("angular");
                if (linear != nullptr && !parseVec3(linear, physics.linearVelocity))
                    return reader.fail(*motion, "linear — ожидается «x y z»");
                if (angular != nullptr && !parseVec3(angular, physics.angularVelocity))
                    return reader.fail(*motion, "angular — ожидается «x y z»");
            }
            return true;
        }

        bool readCollisions(Reader& reader, const tinyxml2::XMLElement& element, std::vector<CollisionShape>& out)
        {
            out.clear();
            for (const tinyxml2::XMLElement* collision = element.FirstChildElement("collision");
                 collision != nullptr; collision = collision->NextSiblingElement("collision"))
            {
                CollisionShape shape;
                if (!readCollision(reader, *collision, shape))
                    return false;
                out.push_back(shape);
            }
            return true;
        }

        bool readStatic(Reader& reader, const tinyxml2::XMLElement& element, StaticAssetState& out)
        {
            return reader.flag(element, "collidable", out.collidable, true)
                && readCollisions(reader, element, out.collisions);
        }

        bool readStructural(Reader& reader, const tinyxml2::XMLElement& element, StructuralAssetState& out)
        {
            return readCollisions(reader, element, out.collisions);
        }

        bool readObject(Reader& reader, const tinyxml2::XMLElement& element, ObjectState& out)
        {
            std::string id;
            std::string type;
            if (!reader.text(element, "id", id)
                || !reader.text(element, "name", out.name)
                || !reader.text(element, "resource", out.resource)
                || !reader.text(element, "type", type))
                return false;

            uint64_t idValue = 0;
            if (!parseUInt64(id, idValue) || idValue == 0)
                return reader.fail(element, "id — ожидается положительное целое");
            out.id = ObjectID::of(idValue);
            if (out.name.empty())
                return reader.fail(element, "name — пустое имя экземпляра");
            if (out.resource.empty())
                return reader.fail(element, "resource — пустая ссылка на ресурс");
            if (!parseObjectCategory(type, out.category))
                return reader.fail(element, "type — неизвестная категория «" + type + "»");

            const tinyxml2::XMLElement* transform = element.FirstChildElement("transform");
            if (transform == nullptr)
                return reader.fail(element, "ожидается элемент <transform>");
            if (!readTransform(reader, *transform, out.transform))
                return false;

            const char* section = nullptr;
            switch (out.category)
            {
            case ObjectCategory::Character: section = "character"; break;
            case ObjectCategory::PhysicalAsset: section = "physical"; break;
            case ObjectCategory::StaticAsset: section = "static"; break;
            case ObjectCategory::StructuralAsset: section = "structural"; break;
            }
            const tinyxml2::XMLElement* body = element.FirstChildElement(section);
            if (body == nullptr)
                return reader.fail(element, std::string("ожидается элемент <") + section + ">");

            switch (out.category)
            {
            case ObjectCategory::Character:
                return readCharacter(reader, *body, out.character);
            case ObjectCategory::PhysicalAsset:
                return readPhysical(reader, *body, out.physical);
            case ObjectCategory::StaticAsset:
                return readStatic(reader, *body, out.staticAsset);
            case ObjectCategory::StructuralAsset:
                return readStructural(reader, *body, out.structural);
            }
            return false;
        }

        // Документ → состояние; версии формата и повторяющиеся id проверяются здесь,
        // семантика — ObjectFactory::validate при построении объектов.
        bool readScene(Reader& reader, const tinyxml2::XMLDocument& document, SceneState& out)
        {
            const tinyxml2::XMLElement* root = document.RootElement();
            if (root == nullptr || std::string(root->Name()) != "scene")
                return reader.failDocument("корневой элемент — <scene>");

            int format = 0;
            if (root->QueryIntAttribute("format", &format) != tinyxml2::XML_SUCCESS)
                return reader.failDocument("нет атрибута format — версии формата");
            if (format != kSceneFormatVersion)
                return reader.failDocument("версия формата " + std::to_string(format)
                                           + " не поддерживается — ожидается "
                                           + std::to_string(kSceneFormatVersion));

            if (!reader.number(*root, "floor_height", out.floorHeight, 0.0))
                return false;

            std::set<uint64_t> ids;
            for (const tinyxml2::XMLElement* object = root->FirstChildElement("object");
                 object != nullptr; object = object->NextSiblingElement("object"))
            {
                ObjectState entry;
                if (!readObject(reader, *object, entry))
                    return false;
                if (!ids.insert(entry.id.value).second)
                    return reader.fail(*object, "повторяющийся id " + std::to_string(entry.id.value));
                out.objects.push_back(std::move(entry));
            }
            return true;
        }

        // --- Запись ---------------------------------------------------------------------

        void setVec3(tinyxml2::XMLElement* element, const char* name, const osg::Vec3d& value)
        {
            element->SetAttribute(name, formatVec3(value).c_str());
        }

        void setQuat(tinyxml2::XMLElement* element, const char* name, const osg::Quatd& value)
        {
            element->SetAttribute(name, formatQuat(value).c_str());
        }

        void setNumber(tinyxml2::XMLElement* element, const char* name, double value)
        {
            element->SetAttribute(name, formatDouble(value).c_str());
        }

        void setBool(tinyxml2::XMLElement* element, const char* name, bool value)
        {
            element->SetAttribute(name, value ? "true" : "false");
        }

        void addCollision(tinyxml2::XMLDocument& document, tinyxml2::XMLElement* parent,
                          const CollisionShape& shape)
        {
            tinyxml2::XMLElement* element = document.NewElement("collision");
            element->SetAttribute("shape", wos::toString(shape.type));
            switch (shape.type)
            {
            case CollisionShapeType::Box:
                setVec3(element, "halfExtents", shape.halfExtents);
                break;
            case CollisionShapeType::Sphere:
                setNumber(element, "radius", shape.radius);
                break;
            case CollisionShapeType::Capsule:
                setNumber(element, "radius", shape.radius);
                setNumber(element, "halfHeight", shape.halfHeight);
                break;
            }
            if (shape.offset.length2() > 0.0)
                setVec3(element, "offset", shape.offset);
            if (!(shape.rotation == osg::Quatd()))
                setQuat(element, "rotation", shape.rotation);
            parent->InsertEndChild(element);
        }

        void addObject(tinyxml2::XMLDocument& document, tinyxml2::XMLElement* root, const ObjectState& object)
        {
            tinyxml2::XMLElement* element = document.NewElement("object");
            element->SetAttribute("id", std::to_string(object.id.value).c_str());
            element->SetAttribute("name", object.name.c_str());
            element->SetAttribute("type", wos::toString(object.category));
            element->SetAttribute("resource", object.resource.c_str());

            tinyxml2::XMLElement* transform = document.NewElement("transform");
            setVec3(transform, "position", object.transform.position);
            setQuat(transform, "rotation", object.transform.rotation);
            setVec3(transform, "scale", object.transform.scale);
            element->InsertEndChild(transform);

            switch (object.category)
            {
            case ObjectCategory::Character:
            {
                const CharacterState& state = object.character;
                tinyxml2::XMLElement* body = document.NewElement("character");
                setNumber(body, "maxHealth", state.maxHealth);
                setNumber(body, "health", state.health);
                body->SetAttribute("deathPolicy", wos::toString(state.deathPolicy));
                body->SetAttribute("controller", wos::toString(state.controllerKind));
                if (!state.model.empty())
                    body->SetAttribute("model", state.model.c_str());
                if (!state.skeleton.empty())
                    body->SetAttribute("skeleton", state.skeleton.c_str());

                tinyxml2::XMLElement* controller = document.NewElement("controller");
                setNumber(controller, "heading", state.controller.heading);
                setNumber(controller, "time", state.controller.time);
                body->InsertEndChild(controller);

                tinyxml2::XMLElement* animation = document.NewElement("animation");
                if (!state.animation.skeleton.empty())
                    animation->SetAttribute("skeleton", state.animation.skeleton.c_str());
                if (!state.animation.clip.empty())
                    animation->SetAttribute("clip", state.animation.clip.c_str());
                setNumber(animation, "time", state.animation.time);
                setBool(animation, "playing", state.animation.playing);
                setBool(animation, "active", state.animation.active);
                body->InsertEndChild(animation);

                tinyxml2::XMLElement* ragdoll = document.NewElement("ragdoll");
                if (!state.ragdoll.profile.empty())
                    ragdoll->SetAttribute("profile", state.ragdoll.profile.c_str());
                setBool(ragdoll, "active", state.ragdoll.active);
                body->InsertEndChild(ragdoll);
                element->InsertEndChild(body);
                break;
            }
            case ObjectCategory::PhysicalAsset:
            {
                const PhysicalAssetState& state = object.physical;
                tinyxml2::XMLElement* body = document.NewElement("physical");
                setNumber(body, "mass", state.physics.mass);
                setNumber(body, "friction", state.physics.friction);
                setNumber(body, "restitution", state.physics.restitution);
                setNumber(body, "linearDamping", state.physics.linearDamping);
                setNumber(body, "angularDamping", state.physics.angularDamping);
                setNumber(body, "maxDurability", state.durability.maxDurability);
                setNumber(body, "durability", state.durability.currentDurability);
                addCollision(document, body, state.collision);

                tinyxml2::XMLElement* motion = document.NewElement("motion");
                setVec3(motion, "linear", state.physics.linearVelocity);
                setVec3(motion, "angular", state.physics.angularVelocity);
                body->InsertEndChild(motion);
                element->InsertEndChild(body);
                break;
            }
            case ObjectCategory::StaticAsset:
            {
                tinyxml2::XMLElement* body = document.NewElement("static");
                setBool(body, "collidable", object.staticAsset.collidable);
                for (const CollisionShape& shape : object.staticAsset.collisions)
                    addCollision(document, body, shape);
                element->InsertEndChild(body);
                break;
            }
            case ObjectCategory::StructuralAsset:
            {
                tinyxml2::XMLElement* body = document.NewElement("structural");
                for (const CollisionShape& shape : object.structural.collisions)
                    addCollision(document, body, shape);
                element->InsertEndChild(body);
                break;
            }
            }
            root->InsertEndChild(element);
        }
    }

    // --- Чтение ------------------------------------------------------------------------

    std::expected<SceneState, Error> parseSceneState(const std::string& xml, const std::string& origin)
    {
        Reader reader;
        reader.origin = origin.empty() ? std::string("scene") : origin;

        tinyxml2::XMLDocument document;
        const tinyxml2::XMLError parsed = document.Parse(xml.c_str());
        if (parsed != tinyxml2::XML_SUCCESS)
        {
            std::string details = document.ErrorStr();
            while (!details.empty() && (details.back() == '\n' || details.back() == '\r'))
                details.pop_back();
            if (!details.empty())
                details = ": " + details;
            reader.failDocument("XML не разобран (" + std::string(tinyxml2::XMLDocument::ErrorIDToName(parsed)) + ")" + details);
            return std::unexpected(reader.error);
        }

        SceneState state;
        if (!readScene(reader, document, state))
            return std::unexpected(reader.error);
        return state;
    }

    std::expected<SceneState, Error> loadSceneFile(const std::string& path)
    {
        tinyxml2::XMLDocument document;
        if (document.LoadFile(path.c_str()) != tinyxml2::XML_SUCCESS)
        {
            std::string details = document.ErrorStr();
            while (!details.empty() && (details.back() == '\n' || details.back() == '\r'))
                details.pop_back();
            if (!details.empty())
                details = ": " + details;
            return std::unexpected(Error(ErrorCode::BadFormat,
                                         path + "(" + std::to_string(document.ErrorLineNum()) + "): файл не прочитан"
                                             + details,
                                         ObjectID::invalid(), path));
        }

        Reader reader;
        reader.origin = path;
        SceneState state;
        if (!readScene(reader, document, state))
        {
            reader.error.resource = path;
            return std::unexpected(reader.error);
        }
        return state;
    }

    // --- Запись ------------------------------------------------------------------------

    std::expected<std::string, Error> serializeSceneState(const SceneState& state)
    {
        // Некорректное состояние не записывается: описания проверяет фабричный валидатор.
        if (!std::isfinite(state.floorHeight))
            return std::unexpected(Error(ErrorCode::InvalidArgument, "floor_height: нечисловое значение"));
        for (const ObjectState& object : state.objects)
        {
            std::string reason;
            if (!ObjectFactory::validate(object, &reason))
                return std::unexpected(Error(ErrorCode::InvalidArgument, reason, object.id, object.resource));
        }

        tinyxml2::XMLDocument document;
        document.InsertEndChild(document.NewDeclaration());
        tinyxml2::XMLElement* root = document.NewElement("scene");
        root->SetAttribute("format", kSceneFormatVersion);
        setNumber(root, "floor_height", state.floorHeight);
        document.InsertEndChild(root);
        for (const ObjectState& object : state.objects)
            addObject(document, root, object);

        tinyxml2::XMLPrinter printer;
        document.Print(&printer);
        return std::string(printer.CStr());
    }

    std::expected<void, Error> saveSceneFile(const std::string& path, const SceneState& state)
    {
        const std::expected<std::string, Error> text = serializeSceneState(state);
        if (!text)
            return std::unexpected(text.error());

        const std::filesystem::path target(path);
        std::filesystem::path temporary = target;
        temporary += ".tmp";

        const auto discardTemporary = [&temporary]()
        {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
        };

        // 1. Запись во временный файл рядом с целевым (та же файловая система).
        {
            std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
            if (!stream)
                return std::unexpected(Error(ErrorCode::IoFailure,
                                             "не удалось открыть временный файл " + temporary.string(),
                                             ObjectID::invalid(), path));
            stream << *text;
            stream.flush();
            if (!stream)
            {
                discardTemporary();
                return std::unexpected(Error(ErrorCode::IoFailure, "запись не завершена: " + temporary.string(),
                                             ObjectID::invalid(), path));
            }
        }

        // 2. Проверка: временный файл читается обратно и даёт то же состояние.
        const std::expected<SceneState, Error> check = loadSceneFile(temporary.string());
        if (!check || !(*check == state))
        {
            discardTemporary();
            const std::string reason = check ? "повторное чтение дало другое состояние" : check.error().message;
            return std::unexpected(Error(ErrorCode::IoFailure, "времененный файл не прошёл проверку: " + reason,
                                         ObjectID::invalid(), path));
        }

        // 3. Замена целевого файла (на Windows — MoveFileEx с заменой существующего).
        std::error_code code;
        std::filesystem::rename(temporary, target, code);
        if (code)
        {
            discardTemporary();
            return std::unexpected(Error(ErrorCode::IoFailure, "не удалось заменить файл: " + code.message(),
                                         ObjectID::invalid(), path));
        }
        return {};
    }
} // namespace wos
