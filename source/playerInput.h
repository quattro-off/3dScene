#pragma once

// Ввод игрока из SDL3: клавиатура и мышь за кадр - в character::PlayerInput. Сам решатель
// (модуль character) ничего не знает об SDL: здесь только чтение состояния и фронты клавиш.
//
// Раскладка - по скан-кодам (физическим клавишам), поэтому работает и в русской раскладке:
// WASD - ходьба (в свободной камере - движение камеры, с QE вверх и вниз), RMB - поворот
// головы или орбиты, колесо - масштаб орбиты, Shift - прицел, 1/2/3 - вид, 4 - свободная
// камера, R - ружьё, T - телепорт в противоположную точку.
//
// Пока ImGui захватил мышь или клавиатуру (текстовое поле, окно поверх), ввод игрока пуст.

#include <SDL3/SDL.h>

#include "imgui.h"

#include "character/Player.h"

#include <array>
#include <cstdint>

namespace app
{
    class PlayerInputReader
    {
    public:
        // Ввод за кадр. _position - точка стояния персонажа (для телепорта в противоположную точку).
        character::PlayerInput    read(double _dt, const osg::Vec3d& _position);

    private:
        // Была ли клавиша нажата в прошлом кадре: нажатие (фронт) - только в кадре, когда она нажата, а в прошлом кадре не была.
        std::array<bool, SDL_SCANCODE_COUNT>      down_ {};
    };

    inline character::PlayerInput  PlayerInputReader::read(double _dt, const osg::Vec3d& _position)
    {
        character::PlayerInput input;
        input.dt = _dt;

        const ImGuiIO& io = ImGui::GetIO();
        const bool capture_keyboard = io.WantCaptureKeyboard;
        const bool capture_mouse = io.WantCaptureMouse;

        const bool* keyboard = SDL_GetKeyboardState(nullptr);
        const auto key = [keyboard, capture_keyboard](SDL_Scancode _code)
        {
            return !capture_keyboard && keyboard[_code];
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

        // Мышь: положение кнопок и относительное перемещение с прошлого вызова (SDL отдаёт и
        // обнуляет его сам). Движение учитывается только при зажатой RMB.
        float mouse_x = 0.0f;
        float mouse_y = 0.0f;
        const SDL_MouseButtonFlags buttons = SDL_GetMouseState(nullptr, nullptr);
        const float relative_x = static_cast<float>(SDL_GetRelativeMouseState(&mouse_x, &mouse_y));
        const bool right_button = !capture_mouse && (buttons & SDL_BUTTON_MASK(SDL_BUTTON_RIGHT)) != 0;

        // Колесо за кадр - из ImGui: его бэкенд SDL3 накапливает события колеса и обнуляет их в NewFrame.
        input.wheel = capture_mouse ? 0.0 : static_cast<double>(io.MouseWheel);

        if (right_button)
        {
            input.look_dx = relative_x;
            input.look_dy = mouse_y;
            input.mouse_dx = relative_x;
            input.mouse_dy = mouse_y;
        }

        // WASD.
        input.move_forward = key(SDL_SCANCODE_W);
        input.move_back = key(SDL_SCANCODE_S);
        input.move_left = key(SDL_SCANCODE_A);
        input.move_right = key(SDL_SCANCODE_D);
        input.move_up = static_cast<double>(int(key(SDL_SCANCODE_E)) - int(key(SDL_SCANCODE_Q)));

        for (std::size_t i = 0; i < down_.size(); ++i)
            down_[i] = keyboard[i] != false;

        return input;
    }
} // namespace app
