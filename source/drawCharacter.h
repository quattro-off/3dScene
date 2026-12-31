#pragma once

// Отрисовка персонажа модуля character (сабмодуль character) средствами glscene::Renderer.
// Модель задана данными модуля (character/ModelParts.h: части тела и ружья, цвета материалов),
// здесь она переводится в параллелепипеды. Оси проекта: X — вперёд, Y — вверх, Z — вправо.
//
// Матрица части в осях мира — её рамка, умноженная на рамку владельца (в osgMath a * b значит
// «сначала a, потом b»): тело задано в осях персонажа, правая рука и ружьё — в осях своих рамок.
//
// Зависимости: glScene.h, playerCamera.h и заголовки модуля character.

#include "glScene.h"
#include "playerCamera.h"

#include "character/Character.h"
#include "character/ModelParts.h"
#include "character/WeaponModel.h"

#include <array>

namespace app
{
    // Цвет материала модели — данные модуля (material_rgb), здесь — только тип рендерера.
    inline glscene::Color    part_color(character::PartMaterial _material)
    {
        const std::array<unsigned char, 3> rgb = character::material_rgb(_material);
        return {rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f};
    }

    // Часть модели — параллелепипед: центр и размеры в пикселях скина, в осях рамки _frame
    // (матрица рамки в осях мира). Вызывается внутри кадра glscene::Renderer.
    inline void    draw_part(glscene::Renderer& _renderer, const osg::Matrixd& _frame
                             , const osg::Vec3d& _center, const osg::Vec3d& _size
                             , const glscene::Color& _color)
    {
        _renderer.DrawBox(_frame, _center * character::Character::pixel
                          , _size * (character::Character::pixel * 0.5), _color);
    }

    // Часть в осях мира: рамка части, умноженная на рамку владельца.
    inline void    draw_part_in(glscene::Renderer& _renderer, const osg::Matrixd& _owner
                                , const character::Part& _part)
    {
        draw_part(_renderer, _owner, _part.center, _part.size, part_color(_part.material));
    }

    // Ружьё из rifle_parts() в осях его рамки (матрица рамки в осях мира).
    inline void    draw_rifle(glscene::Renderer& _renderer, const osg::Matrixd& _frame)
    {
        for (const character::RiflePart& part : character::rifle_parts())
            draw_part(_renderer, _frame, part.center, part.size
                      , part_color(character::part_material(part.material)));
    }

    // Персонаж: тело, правая рука и ружьё — за спиной или у плеча, как задано в _character.
    // Поза тела (стоя, пригнувшись или лежа) — в _character.locomotion.action(): части собираются
    // под неё (стойка на колене, тело лицом вниз). Вызывается внутри кадра glscene::Renderer.
    inline void    draw_character(glscene::Renderer& _renderer, const character::Character& _character)
    {
        // Тело задано в осях персонажа, правая рука и ружьё — в осях своих рамок.
        const osg::Matrixd character_frame = _character.frame();

        for (const character::Part& part : character::body_parts(_character.locomotion.action()))
            draw_part_in(_renderer, character_frame, part);

        draw_part_in(_renderer, _character.right_arm_frame() * character_frame
                     , character::right_arm_part());

        draw_rifle(_renderer, _character.rifle_frame() * character_frame);
    }

    // Оружие от первого лица — отдельным проходом (Renderer::DrawFirstPerson): своё поле зрения
    // _weapon_fov (градусы; модель не растягивается при оптическом приближении), своя ближняя
    // плоскость, оружие всегда перед геометрией мира. Это ружьё наготове и правая рука на нём
    // (WeaponModel), а не ружьё персонажа: в первом виде тело скрыто, и ружьё вместе с ним.
    // Ружьё закреплено за персонажем: _head — поза его взгляда, _camera — поза камеры, как её
    // видит проход. Вызывается внутри кадра glscene::Renderer.
    inline void    draw_weapon(glscene::Renderer& _renderer, const character::WeaponModel& _weapon
                               , double _weapon_fov, const osg::Matrixd& _camera
                               , const osg::Matrixd& _head)
    {
        _renderer.DrawFirstPerson(static_cast<float>(_weapon_fov * kDegToRad),
                                  [&_weapon, &_camera, &_head](glscene::Renderer& _pass)
        {
            // Рамка ружья в осях камеры прохода; рамка руки задана в осях ружья — сначала она.
            const osg::Matrixd rifle = _weapon.rifle_frame(_camera, _head);

            draw_rifle(_pass, rifle);

            const character::Part arm = character::weapon_arm_part();
            draw_part(_pass, _weapon.arm_frame() * rifle, arm.center, arm.size
                      , part_color(arm.material));
        });
    }
} // namespace app
