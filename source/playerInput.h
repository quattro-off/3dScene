#pragma once

// Ввод игрока из SDL3: клавиатура и мышь за кадр - в character::PlayerInput. Сам решатель
// (модуль character) ничего не знает об SDL: здесь только чтение состояния и фронты клавиш.
//
// Раскладка - по скан-кодам (физическим клавишам), поэтому работает и в русской раскладке:
// WASD - ходьба (в свободной камере - движение камеры, с QE вверх и вниз), RMB - поворот
// головы или орбиты, колесо - масштаб орбиты, Shift - прицел, 1/2/3 - вид, 4 - свободная
// камера, R - ружьё, T - телепорт в противоположную точку, Space - бег, Ctrl - спринт,
// C - пригнуться, X - лечь (удержание).
//
// Пока ImGui захватил мышь или клавиатуру (текстовое поле, окно поверх), ввод игрока пуст.

#include <SDL3/SDL.h>

#include "imgui.h"

#include "character/Player.h"

#include <array>
#include <cstdint>

namespace app
{
    // Мышь за кадр - как её отдаёт SDL3 и ImGui.
    struct MouseFrame
    {
        SDL_MouseButtonFlags  buttons = 0;             // SDL_BUTTON_MASK(SDL_BUTTON_*), нажатые кнопки
        float                 dx = 0.0f;               // пикселей вправо за кадр
        float                 dy = 0.0f;               // пикселей вниз за кадр
        double                wheel = 0.0;             // щелчков за кадр
    };

    class PlayerInputReader
    {
    public:
        // Ввод за кадр; состояние устройств читается у SDL3 и ImGui. _position - точка стояния
        // персонажа (для телепорта в противоположную точку).
        character::PlayerInput    read(double _dt, const osg::Vec3d& _position);

        // То же по состоянию устройств, заданному снаружи: _keyboard - клавиши, как у
        // SDL_GetKeyboardState(), _mouse - мышь; _capture_keyboard и _capture_mouse - ImGui
        // захватил клавиатуру или мышь (io.WantCaptureKeyboard, io.WantCaptureMouse).
        character::PlayerInput    read(double _dt, const osg::Vec3d& _position, const bool* _keyboard
                                       , const MouseFrame& _mouse
                                       , bool _capture_keyboard, bool _capture_mouse);

    private:
        // Была ли клавиша нажата в прошлом кадре: нажатие (фронт) - только в кадре, когда она нажата, а в прошлом кадре не была.
        std::array<bool, SDL_SCANCODE_COUNT>      down_ {};
    };

    inline character::PlayerInput  PlayerInputReader::read(double _dt, const osg::Vec3d& _position)
    {
        const ImGuiIO& io = ImGui::GetIO();

        // SDL отдаёт перемещение через параметры и обнуляет его до следующего вызова, а сама
        // функция возвращает состояние кнопок.
        MouseFrame mouse;
        mouse.buttons = SDL_GetRelativeMouseState(&mouse.dx, &mouse.dy);
        mouse.wheel = io.MouseWheel;

        return read(_dt, _position, SDL_GetKeyboardState(nullptr), mouse
                    , io.WantCaptureKeyboard, io.WantCaptureMouse);
    }

    inline character::PlayerInput  PlayerInputReader::read(double _dt, const osg::Vec3d& _position
                                                           , const bool* _keyboard, const MouseFrame& _mouse
                                                           , bool _capture_keyboard, bool _capture_mouse)
    {
        character::PlayerInput input;
        input.dt = _dt;

        const auto key = [_keyboard, _capture_keyboard](SDL_Scancode _code)
        {
            return !_capture_keyboard && _keyboard[_code];
        };

        // Фронт клавиши: нажата сейчас и не была нажата в прошлом кадре.
        const auto pressed = [&key, this](SDL_Scancode _code)
        {
            return key(_code) && !down_[static_cast<std::size_t>(_code)];
        };

        input.aim = key(SDL_SCANCODE_LSHIFT) || key(SDL_SCANCODE_RSHIFT);

        if (pressed(SDL_SCANCODE_1))
            input.view = character::ViewMode::first_person;
        if (pressed(SDL_SCANCODE_2))
            input.view = character::ViewMode::third_person;
        if (pressed(SDL_SCANCODE_3))
            input.view = character::ViewMode::orbit;
        if (pressed(SDL_SCANCODE_4))
            input.free_camera = true;

        input.toggle_rifle = pressed(SDL_SCANCODE_R);

        if (pressed(SDL_SCANCODE_T))
            input.teleport_to = osg::Vec3d(-_position[0], _position[1], -_position[2]);

        // Мышь учитывается только при зажатой RMB.
        const bool right_button = !_capture_mouse
                                  && (_mouse.buttons & SDL_BUTTON_MASK(SDL_BUTTON_RIGHT)) != 0;

        if (right_button)
        {
            input.look_dx = _mouse.dx;
            input.look_dy = _mouse.dy;
            input.mouse_dx = _mouse.dx;
            input.mouse_dy = _mouse.dy;
        }

        // Колесо за кадр - из ImGui: его бэкенд SDL3 накапливает события колеса и обнуляет их в NewFrame.
        input.wheel = _capture_mouse ? 0.0 : _mouse.wheel;

        // WASD.
        input.move_forward = key(SDL_SCANCODE_W);
        input.move_back = key(SDL_SCANCODE_S);
        input.move_left = key(SDL_SCANCODE_A);
        input.move_right = key(SDL_SCANCODE_D);
        input.move_up = static_cast<double>(int(key(SDL_SCANCODE_E)) - int(key(SDL_SCANCODE_Q)));

        // Походка: с Ctrl - спринт, с Space - бег; иначе шаг. Скорость при этом меняется
        // плавно - в Character::locomotion (модуль character).
        if (key(SDL_SCANCODE_LCTRL) || key(SDL_SCANCODE_RCTRL))
            input.gait = character::Gait::sprint;
        else if (key(SDL_SCANCODE_SPACE))
            input.gait = character::Gait::run;

        // Положения: C - пригнуться, X - лечь (удержание); отпущено - стоять. Переход гасит
        // скорость до нуля за время из LocomotionConfig, затем возвращает её к походке положения.
        input.action = key(SDL_SCANCODE_C) ? EUnitMovementStatus::move_crouch
                     : key(SDL_SCANCODE_X) ? EUnitMovementStatus::move_prone
                                           : EUnitMovementStatus::move_stand;

        for (std::size_t i = 0; i < down_.size(); ++i)
            down_[i] = _keyboard[i] != false;

        return input;
    }
} // namespace app
