#pragma once

// Модель данных анимации: кадры, треки, клипы (спецификация Animation v1.0 § 3).
// Только osgMath и стандартная библиотека.
//
// Шаблон подсистемы анимации (спецификация § 2.4): состав полей --- каркас для
// будущего наполнения; загрузчик клипов не реализован.
//
// Единицы: метры, секунды; ориентации — кватернионы.

#include <cstddef>
#include <string>
#include <vector>

#include <osg/Quatd>
#include <osg/Vec3d>

namespace anim
{
    // Ключевой кадр: время и значение (ориентация или смещение).
    struct Keyframe
    {
        double time = 0.0;        // с, от начала клипа
        osg::Quatd rotation{};    // трек кости: локальная ориентация
        osg::Vec3d translation{}; // трек корня: мировое смещение
    };

    // Трек кости: кадры локальных ориентаций одной кости.
    struct BoneTrack
    {
        std::string boneId;            // id кости в Skeleton::bone_names
        std::vector<Keyframe> keys;    // отсортированы по времени
    };

    // Клип — одна секция <root> и набор <bone> файла (§ 3.3).
    struct AnimationClip
    {
        static constexpr size_t npos = static_cast<size_t>(-1);

        std::string name;              // имя файла без расширения
        int fps = 0;                   // номинальная частота кадров
        double duration = 0.0;         // с; максимум времён кадров
        std::vector<BoneTrack> tracks;
        std::vector<Keyframe> root;    // трек корня; пусто — корень неподвижен
    };
} // namespace anim