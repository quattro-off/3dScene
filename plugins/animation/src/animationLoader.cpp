#include "animation/animationLoader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <assimp/Importer.hpp>
#include <assimp/anim.h>
#include <assimp/scene.h>

#include <osg/mathCompat.h>

#include "skeleton.h"

namespace
{
    using anim::BoneTrack;
    using anim::PositionKey;
    using anim::RotationKey;

    // Скалярное произведение кватернионов: знак отличает короткую дугу slerp
    // от длинной (тот же поворот с противоположными компонентами).
    double quaternionDot(const osg::Quatd& a, const osg::Quatd& b)
    {
        return a.x() * b.x() + a.y() * b.y() + a.z() * b.z() + a.w() * b.w();
    }

    std::string channelName(const aiNodeAnim& channel)
    {
        return std::string(channel.mNodeName.data, channel.mNodeName.length);
    }

    // «анимация некорректна: <path> (<причина>)».
    std::string malformed(const std::string& path, const std::string& reason)
    {
        return "анимация некорректна: " + path + " (" + reason + ")";
    }

    // Времена потока ключей конечны и строго возрастают.
    template <typename Key>
    bool timesIncrease(const Key* keys, unsigned int count)
    {
        for (unsigned int index = 0; index < count; ++index)
        {
            const double time = keys[index].mTime;
            if (!std::isfinite(time))
                return false;
            if (index > 0 && !(time > keys[index - 1].mTime))
                return false;
        }
        return true;
    }

    // Проверяет данные канала (спецификация § 4.2): false — причина в reason.
    bool channelIsValid(const aiNodeAnim& channel, std::string& reason)
    {
        const std::string name = channelName(channel);
        if (channel.mNumPositionKeys == 0 && channel.mNumRotationKeys == 0)
        {
            reason = "канал " + name + " без ключей";
            return false;
        }

        if (!timesIncrease(channel.mPositionKeys, channel.mNumPositionKeys) ||
            !timesIncrease(channel.mRotationKeys, channel.mNumRotationKeys))
        {
            reason = "канал " + name + ": время ключей не возрастает";
            return false;
        }

        for (unsigned int index = 0; index < channel.mNumPositionKeys; ++index)
        {
            const aiVector3D& value = channel.mPositionKeys[index].mValue;
            if (!osg::isFinite(osg::Vec3d(static_cast<double>(value.x),
                                          static_cast<double>(value.y),
                                          static_cast<double>(value.z))))
            {
                reason = "канал " + name + ": нечисловое значение";
                return false;
            }
        }

        for (unsigned int index = 0; index < channel.mNumRotationKeys; ++index)
        {
            const aiQuaternion& value = channel.mRotationKeys[index].mValue;
            // У aiQuaternion порядок членов w, x, y, z; Quatd строится из x, y, z, w.
            const osg::Quatd rotation(static_cast<double>(value.x), static_cast<double>(value.y),
                                      static_cast<double>(value.z), static_cast<double>(value.w));
            if (!osg::isValid(rotation))
            {
                reason = "канал " + name + ": нечисловое значение";
                return false;
            }
        }

        return true;
    }

    // Ключи позиции канала: время — в секундах, смещение — Vec3d.
    std::vector<PositionKey> readPositionKeys(const aiNodeAnim& channel, double ticksPerSecond)
    {
        std::vector<PositionKey> keys;
        keys.reserve(channel.mNumPositionKeys);
        for (unsigned int index = 0; index < channel.mNumPositionKeys; ++index)
        {
            const aiVectorKey& key = channel.mPositionKeys[index];
            keys.push_back(PositionKey{
                static_cast<double>(key.mTime) / ticksPerSecond,
                osg::Vec3d(static_cast<double>(key.mValue.x),
                           static_cast<double>(key.mValue.y),
                           static_cast<double>(key.mValue.z))});
        }
        return keys;
    }

    // Ключи поворота канала: единичные кватернионы, знак каждого выбран так,
    // чтобы скалярное произведение с предыдущим ключом было >= 0 (§ 3.1).
    // Интервалы между соседними ключами (в тиках) копятся в intervalsTicks —
    // по ним считается частота ключей клипа.
    std::vector<RotationKey> readRotationKeys(const aiNodeAnim& channel, double ticksPerSecond,
                                              std::vector<double>& intervalsTicks)
    {
        std::vector<RotationKey> keys;
        keys.reserve(channel.mNumRotationKeys);
        for (unsigned int index = 0; index < channel.mNumRotationKeys; ++index)
        {
            const aiQuatKey& key = channel.mRotationKeys[index];
            osg::Quatd rotation(static_cast<double>(key.mValue.x),
                                static_cast<double>(key.mValue.y),
                                static_cast<double>(key.mValue.z),
                                static_cast<double>(key.mValue.w));
            osg::normalize(rotation);

            if (index > 0)
            {
                intervalsTicks.push_back(static_cast<double>(key.mTime) -
                                         static_cast<double>(channel.mRotationKeys[index - 1].mTime));
                if (quaternionDot(keys.back().rotation, rotation) < 0.0)
                    rotation = -rotation;
            }

            keys.push_back(RotationKey{static_cast<double>(key.mTime) / ticksPerSecond, rotation});
        }
        return keys;
    }

    // Частота ключей (§ 3.2): частота тиков, делённая на медиану интервалов
    // между соседними ключами поворота, округлённая до целого; 0 — интервалов нет.
    int keyFrameRate(double ticksPerSecond, std::vector<double>& intervalsTicks)
    {
        if (intervalsTicks.empty())
            return 0;

        const size_t middle = intervalsTicks.size() / 2;
        std::nth_element(intervalsTicks.begin(), intervalsTicks.begin() + static_cast<std::ptrdiff_t>(middle),
                         intervalsTicks.end());
        double median = intervalsTicks[middle];
        if (intervalsTicks.size() % 2 == 0)
        {
            const double lower = *std::max_element(intervalsTicks.begin(),
                                                   intervalsTicks.begin() + static_cast<std::ptrdiff_t>(middle));
            median = 0.5 * (lower + median);
        }

        const double rate = ticksPerSecond / median;
        if (!(rate >= 0.5 && rate < 1.0e9))
            return 0;
        return static_cast<int>(std::lround(rate));
    }
} // namespace

namespace anim
{
    bool loadAnimationClip(const std::string& path, const skel::Skeleton& skeleton,
                           AnimationClip& clip, std::string& error)
    {
        if (path.empty())
        {
            error = "не задан путь к файлу анимации";
            return false;
        }
        if (skeleton.bones.empty())
        {
            error = "скелет не загружен";
            return false;
        }

        // Сцена Assimp живёт до конца вызова. Без постобработки: шаги aiProcess_*
        // переписывают дерево узлов и ключи. Ошибки чтения Assimp перехватывает
        // сам — nullptr и текст GetErrorString(); расширение .anim библиотеке не
        // известно, импортёр выбирается по сигнатуре файла. ScenePreprocessor
        // выполняется всегда: длительность -1 («не задана») заменяется
        // длительностью по ключам, а недостающий поток ключей канала (узел есть
        // в дереве) — фиктивным ключом из матрицы узла. В файлах набора все три
        // потока у каналов есть.
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(path, 0);
        if (scene == nullptr)
        {
            error = "не удалось загрузить анимацию: " + path + " (" + importer.GetErrorString() + ")";
            return false;
        }
        if (scene->mNumAnimations == 0)
        {
            error = "файл не содержит анимаций: " + path;
            return false;
        }
        if (scene->mNumAnimations > 1)
        {
            error = "файл содержит несколько анимаций (" + std::to_string(scene->mNumAnimations) +
                    "), ожидается одна: " + path;
            return false;
        }

        const aiAnimation& animation = *scene->mAnimations[0];
        if (!std::isfinite(animation.mTicksPerSecond) || animation.mTicksPerSecond <= 0.0)
        {
            error = malformed(path, "частота тиков некорректна");
            return false;
        }
        if (!std::isfinite(animation.mDuration) || animation.mDuration < 0.0)
        {
            error = malformed(path, "длительность некорректна");
            return false;
        }
        if (animation.mNumChannels == 0)
        {
            error = malformed(path, "нет каналов");
            return false;
        }

        // Проверки каналов — до пропуска чужих имён: некорректные данные —
        // ошибка и для служебного узла.
        for (unsigned int index = 0; index < animation.mNumChannels; ++index)
        {
            std::string reason;
            if (!channelIsValid(*animation.mChannels[index], reason))
            {
                error = malformed(path, reason);
                return false;
            }
        }

        // Клип собирается в локальный объект и перемещается в clip только при успехе.
        const double ticksPerSecond = animation.mTicksPerSecond;
        AnimationClip loaded;
        loaded.name = std::filesystem::path(path).stem().string();
        loaded.duration = animation.mDuration / ticksPerSecond;

        std::vector<bool> boneTaken(skeleton.bones.size(), false);   // кость уже занята другим каналом
        std::vector<double> intervalsTicks;
        for (unsigned int index = 0; index < animation.mNumChannels; ++index)
        {
            const aiNodeAnim& channel = *animation.mChannels[index];
            const std::string name = channelName(channel);

            // Трек привязывается к кости по id; служебные узлы файла не кости.
            const auto bone = skeleton.bone_names.find(name);
            if (bone == skeleton.bone_names.end() || boneTaken[bone->second])
            {
                ++loaded.skippedChannels;
                continue;
            }
            boneTaken[bone->second] = true;

            BoneTrack track;
            track.boneId = name;
            track.position = readPositionKeys(channel, ticksPerSecond);
            track.rotation = readRotationKeys(channel, ticksPerSecond, intervalsTicks);
            loaded.tracks.push_back(std::move(track));
        }

        if (loaded.tracks.empty())
        {
            error = malformed(path, "нет каналов для костей скелета");
            return false;
        }

        loaded.fps = keyFrameRate(ticksPerSecond, intervalsTicks);

        clip = std::move(loaded);
        error.clear();
        return true;
    }

    bool scanAnimationDirectory(const std::string& dir, std::vector<std::string>& files,
                                std::string& error)
    {
        // С error_code: ошибки каталога — возвращаются, а не бросаются.
        std::error_code ec;
        std::filesystem::directory_iterator it(std::filesystem::path(dir), ec);
        if (ec)
        {
            error = "не удалось открыть каталог анимаций: " + dir + " (" + ec.message() + ")";
            return false;
        }

        std::vector<std::string> found;
        for (const std::filesystem::directory_iterator end; it != end; it.increment(ec))
        {
            if (ec)
                break;      // ошибка чтения элемента — как неудачное открытие

            std::error_code typeError;
            if (!it->is_regular_file(typeError))
                continue;

            // Расширение .anim без учёта регистра.
            std::string extension = it->path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (extension != ".anim")
                continue;

            found.push_back((std::filesystem::path(dir) / it->path().filename()).string());
        }
        if (ec)
        {
            error = "не удалось открыть каталог анимаций: " + dir + " (" + ec.message() + ")";
            return false;
        }

        std::sort(found.begin(), found.end());
        files = std::move(found);
        error.clear();
        return true;
    }
} // namespace anim
