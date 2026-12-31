#pragma once

// Строки оверлея статуса камеры и отладки Locomotion (аналог CameraStatus smoothCamera):
// состояние берётся из модуля character (CameraRig::save() и Character::locomotion), рисуют
// SceneApp::SetStatusLines и SetDebugLines (sceneRender.h). Строки статуса - в левом нижнем
// углу окна, отладочные - в левом верхнем (под подсказкой управления).
//
// Зависимости: заголовки модуля character (Player.h приносит CameraRig.h, Character.h
// и Locomotion.h с ActionEnum.h).

#include "character/Player.h"

#include <format>
#include <numbers>
#include <string>
#include <vector>

namespace app
{
    // Значения вида и прицела - как у CameraInput.
    constexpr double   kFirstPerson = 0.0;
    constexpr double   kOrbitCamera = 2.0;

    // Название режима по состоянию рига. Режим панели - не режим камеры (ТЗ, 1.1, 5.10):
    // поездка к позе из GUI идёт внутри свободной камеры, а поездка к персонажу - выход из неё.
    inline const char* mode_name(const character::CameraState& _state)
    {
        if (_state.free_camera.active)
            return _state.panel.active ? "free camera, pose ride" : "free camera";

        if (_state.panel.active)
            return _state.panel.returning_to_character ? "returning to the character" : "pose ride";

        if (_state.view_goal == kFirstPerson)
            return "first person";

        if (_state.view_goal == kOrbitCamera)
            return "orbit camera";

        return "third person";
    }

    // Строки статуса камеры (левый нижний угол): режим с признаком поездки и строка вида
    // и прицела. Aim - значение канала прицела: 0 без прицела, 1 с прицелом, между ними
    // - переход; FOV - поле зрения кадра, Body - скрыто ли тело в этом кадре.
    inline std::vector<std::string> camera_status_lines(const character::CameraState& _state
                                                      , const character::CameraOutput& _output)
    {
        return {
            std::format("Camera: {}{}", mode_name(_state), _output.moving ? " (moving)" : ""),
            std::format("Aim: {:.2f}   FOV: {:.1f}   Body: {}", _state.aim.value, _output.fovy
                        , _output.hide_body ? "hidden" : "shown"),
        };
    }

    // Строки отладки Locomotion (левый верхний угол): вход кадра - направление относительно
    // камеры и походка с положением, выход - скорость, азимут, рыскание корпуса и перемещение
    // за кадр. Тот же стиль, что у статуса камеры, только угол другой - строки не перекрываются.
    inline std::vector<std::string> locomotion_debug_lines(const character::Character& _character
                                                         , const osg::Vec3d& _direction
                                                         , character::Gait _gait
                                                         , EUnitMovementStatus _action
                                                         , const osg::Vec3d& _moved)
    {
        constexpr double   kDegInRad = 180.0 / std::numbers::pi;

        const char* gait_name = _gait == character::Gait::run ? "run"
                              : _gait == character::Gait::sprint ? "sprint"
                              : _gait == character::Gait::slow ? "slow" : "walk";
        const char* posture_name = _action == EUnitMovementStatus::move_crouch ? "crouch"
                                 : _action == EUnitMovementStatus::move_prone ? "prone" : "stand";

        return {
            std::format("Locomotion in : dir ({:+.2f}, {:+.2f})   gait: {}   posture: {}"
                        , _direction[0], _direction[2], gait_name, posture_name),
            std::format("Locomotion out: speed {:.2f} m/s   azimuth {:.1f} deg   yaw {:.1f} deg"
                        , _character.locomotion.speed()
                        , _character.locomotion.azimuth() * kDegInRad
                        , _character.yaw * kDegInRad),
            std::format("               : moved {:.3f} m   at ({:+.2f}, {:+.2f})"
                        , _moved.length(), _character.position[0], _character.position[2]),
        };
    }
} // namespace app