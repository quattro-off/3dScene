#pragma once

// Камера игрока (модуль character) в терминах приложения: препятствия для рига
// (пол) и поза игрока - матрица вида glscene.

#include <algorithm>

#include <osg/Matrixd>

#include "Collision.h"
#include "glScene.h"

namespace app
{
    // Вертикальный угол обзора игрока — в градусах (character::PlayerOutput::fovy, weapon_fov),
    // рендереру — в радианах.
    constexpr double   kDegToRad = 1.7453292519943295769236907684889e-2;

    // Зазор камеры над полом при проверке препятствий - меньше радиуса сферы
    // коллизий рига (character::CameraConfig::collision_radius, 0,25 м). Лёжа глаза
    // в 0,25 м от пола, и со сферой рига камера третьего вида уже лежит на полу:
    // любой взгляд выше ~4° считался контактом, камера прижималась к голове и тело
    // скрывалось. Пол - плоскость, камера может идти почти вплотную к нему (чуть
    // больше ближней плоскости рендерера, 0,05 м); остальные препятствия приложение
    // считает с радиусом рига.
    constexpr double   kFloorClearance = 0.08;

    // Проверка препятствий для рига (character::CollisionCast): пол - бесконечная
    // плоскость y = _floor. Сфера идёт от _from к _to; результат - расстояние до
    // контакта, как у character::terrain_contact, но зазор над полом - не больше
    // kFloorClearance.
    inline double   floor_camera_contact(const osg::Vec3d& _from, const osg::Vec3d& _to
                                         , double _radius, double _floor = 0.0)
    {
        return character::terrain_contact(_from, _to, _floor, std::min(_radius, kFloorClearance));
    }

    // Матрица вида по позе камеры. Поза (osg::Matrixd) - как у character::PlayerOutput::pose:
    // в строках поворота - оси камеры (вперёд, вверх, вправо) в осях мира, в переносе - её положение.
    // Матрица вида - та же запись столбцами: строка 0 - ось «вправо», строка 1 - «вверх»,
    // строка 2 - «назад» (OpenGL смотрит вдоль -Z), перенос - скалярные произведения осей с положением.
    inline glscene::Mat4  view_from_pose(const osg::Matrixd& _pose)
    {
        const osg::Vec3d right(_pose(2, 0), _pose(2, 1), _pose(2, 2));
        const osg::Vec3d up(_pose(1, 0), _pose(1, 1), _pose(1, 2));
        const osg::Vec3d forward(_pose(0, 0), _pose(0, 1), _pose(0, 2));
        const osg::Vec3d& eye = _pose.getTrans();

        glscene::Mat4 result {};
        result.m[0] = static_cast<float>(right.x);     result.m[4] = static_cast<float>(right.y);     result.m[8]  = static_cast<float>(right.z);
        result.m[1] = static_cast<float>(up.x);        result.m[5] = static_cast<float>(up.y);        result.m[9]  = static_cast<float>(up.z);
        result.m[2] = static_cast<float>(-forward.x);  result.m[6] = static_cast<float>(-forward.y);  result.m[10] = static_cast<float>(-forward.z);
        result.m[12] = static_cast<float>(-(right * eye));
        result.m[13] = static_cast<float>(-(up * eye));
        result.m[14] = static_cast<float>(forward * eye);
        result.m[15] = 1.0f;
        return result;
    }
} // namespace app
