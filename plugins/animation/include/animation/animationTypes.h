#pragma once

// Модель данных анимации: ключи, треки, клипы (спецификация Animation v1.0 § 3).
// Только osgMath и стандартная библиотека.
//
// Клип — результат чтения файла *.anim (бинарный дамп сцены Assimp, § 3.3):
// трек повторяет канал aiNodeAnim — два независимых потока ключей одной
// кости. Ключи масштаба в модель не переносятся.
//
// Единицы: метры, секунды; ориентации — кватернионы.

#include <cstddef>
#include <string>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

namespace anim
{
    // Ключ позиции: время и смещение сустава кости от сустава родителя
    // (в системе родителя — то же, что Bone::length).
    struct PositionKey
    {
        double time = 0.0;          // с, от начала клипа
        osg::Vec3d translation{};
    };

    // Ключ поворота: время и ориентация кости относительно родителя
    // (единичный кватернион — то же, что Bone::orientation).
    struct RotationKey
    {
        double time = 0.0;          // с, от начала клипа
        osg::Quatd rotation{};
    };

    // Трек кости: два независимых потока ключей одной кости; время в каждом
    // строго возрастает, поток может быть пуст.
    struct BoneTrack
    {
        std::string boneId;                 // id кости в Skeleton::bone_names
        std::vector<PositionKey> position;  // пуст — смещение кости не анимировано
        std::vector<RotationKey> rotation;  // пуст — ориентация кости не анимирована
    };

    // Клип — одна анимация файла *.anim (§ 3.2).
    struct AnimationClip
    {
        static constexpr size_t npos = static_cast<size_t>(-1);

        std::string name;                    // имя файла без расширения
        int fps = 0;                         // частота ключей, с^-1; 0 — меньше двух ключей
        double duration = 0.0;               // с; длительность анимации файла
        std::vector<BoneTrack> tracks;       // в порядке каналов файла; только кости скелета
        unsigned int skippedChannels = 0;    // каналы файла, не попавшие в треки (не кость или повтор)
    };
} // namespace anim
