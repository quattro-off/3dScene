#include "animation/animationLoader.h"

#include "tinyxml2.h"

#include <algorithm>
#include <filesystem>
#include <string>

#include "skeleton.h"

namespace anim
{
    namespace
    {
        // Число из атрибута; false — атрибута нет или это не число.
        // В этой версии tinyxml2 Attribute() возвращает только const char*.
        bool ReadNumber(::tinyxml2::XMLElement* element, const char* name, double& out)
        {
            const char* text = element->Attribute(name);
            if (text == nullptr)
                return false;
            try
            {
                out = std::stod(text);
            }
            catch (const std::exception&)
            {
                return false;
            }
            return true;
        }

        // Кватернион из четырёх атрибутов; false — атрибута нет.
        bool ReadQuat(::tinyxml2::XMLElement* key, osg::Quatd& out)
        {
            double qx = 0.0, qy = 0.0, qz = 0.0, qw = 0.0;
            if (!ReadNumber(key, "qx", qx) || !ReadNumber(key, "qy", qy) ||
                !ReadNumber(key, "qz", qz) || !ReadNumber(key, "qw", qw))
                return false;
            out = osg::Quatd(qx, qy, qz, qw);
            return true;
        }

        // Смещение из трёх атрибутов; false — атрибута нет.
        bool ReadVec(::tinyxml2::XMLElement* key, osg::Vec3d& out)
        {
            double tx = 0.0, ty = 0.0, tz = 0.0;
            if (!ReadNumber(key, "tx", tx) || !ReadNumber(key, "ty", ty) ||
                !ReadNumber(key, "tz", tz))
                return false;
            out = osg::Vec3d(tx, ty, tz);
            return true;
        }
    } // namespace

    bool loadAnimationClip(const std::string& path, const skel::Skeleton& skeleton,
                           AnimationClip& clip, std::string& error)
    {
        AnimationClip candidate;

        ::tinyxml2::XMLDocument doc;
        auto result = doc.LoadFile(path.c_str());
        if (result != ::tinyxml2::XMLError::XML_SUCCESS)
        {
            error = "не открылся файл: " + path;
            return false;
        }

        ::tinyxml2::XMLElement* root = doc.FirstChildElement("animation");
        if (root == nullptr)
        {
            error = "нет корня <animation>: " + path;
            return false;
        }

        double version = 0.0;
        if (!ReadNumber(root, "version", version) || version != 1.0)
        {
            error = "неподдерживаемая версия клипа: " + path;
            return false;
        }

        double fps = 0.0;
        if (ReadNumber(root, "fps", fps))
            candidate.fps = static_cast<int>(fps);

        // Трек корня: <root> с ключами <key time tx ty tz>.
        if (::tinyxml2::XMLElement* rootTrack = root->FirstChildElement("root"))
        {
            double lastTime = -1.0;
            for (::tinyxml2::XMLElement* key = rootTrack->FirstChildElement("key");
                 key != nullptr; key = key->NextSiblingElement("key"))
            {
                double time = 0.0;
                if (!ReadNumber(key, "time", time))
                {
                    error = "ключ корня без time: " + path;
                    return false;
                }
                if (!(time > lastTime))
                {
                    error = "времена корня не возрастают: " + path;
                    return false;
                }
                Keyframe frame;
                frame.time = time;
                if (!ReadVec(key, frame.translation))
                {
                    error = "ключ корня без tx/ty/tz: " + path;
                    return false;
                }
                candidate.root.push_back(frame);
                lastTime = time;
                candidate.duration = std::max(candidate.duration, time);
            }
        }

        // Треки костей: <bone id> с ключами <key time qx qy qz qw>.
        for (::tinyxml2::XMLElement* boneElement = root->FirstChildElement("bone");
             boneElement != nullptr; boneElement = boneElement->NextSiblingElement("bone"))
        {
            const char* boneId = boneElement->Attribute("id");
            if (boneId == nullptr)
            {
                error = "<bone> без id: " + path;
                return false;
            }

            // id должен быть в скелете.
            if (skeleton.bone_names.find(ed::string(boneId)) == skeleton.bone_names.end())
            {
                error = "кость не найдена в скелете: " + std::string(boneId);
                return false;
            }

            BoneTrack track;
            track.boneId = boneId;
            double lastTime = -1.0;
            for (::tinyxml2::XMLElement* key = boneElement->FirstChildElement("key");
                 key != nullptr; key = key->NextSiblingElement("key"))
            {
                double time = 0.0;
                if (!ReadNumber(key, "time", time))
                {
                    error = "ключ кости без time: " + path;
                    return false;
                }
                if (!(time > lastTime))
                {
                    error = "времена кости не возрастают: " + std::string(boneId);
                    return false;
                }
                Keyframe frame;
                frame.time = time;
                if (!ReadQuat(key, frame.rotation))
                {
                    error = "ключ кости без qx/qy/qz/qw: " + std::string(boneId);
                    return false;
                }
                track.keys.push_back(frame);
                lastTime = time;
                candidate.duration = std::max(candidate.duration, time);
            }

            if (track.keys.empty())
            {
                error = "пустой трек кости: " + std::string(boneId);
                return false;
            }
            candidate.tracks.push_back(std::move(track));
        }

        if (candidate.tracks.empty() && candidate.root.empty())
        {
            error = "пустой клип: " + path;
            return false;
        }

        // Имя клипа — имя файла без расширения.
        const std::filesystem::path filePath(path);
        candidate.name = filePath.stem().string();

        clip = std::move(candidate);
        return true;
    }

    bool scanAnimationDirectory(const std::string& dir,
                                std::vector<std::string>& files,
                                std::string& error)
    {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec))
        {
            // При ошибке files не меняется (§ 4.2): очистка — только после успеха.
            error = "каталог не открылся: " + dir;
            return false;
        }

        files.clear();

        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            if (entry.is_regular_file(ec) && entry.path().extension() == ".xml")
                files.push_back(entry.path().string());
        }
        std::sort(files.begin(), files.end());
        return true;
    }
} // namespace anim