#include "playerInput.h"

#include "testUtils.h"

#include <gtest/gtest.h>

#include <array>
#include <optional>

namespace
{
    // Клавиатура SDL3: состояние клавиш, как у SDL_GetKeyboardState().
    struct Keyboard
    {
        std::array<bool, SDL_SCANCODE_COUNT>   state {};

        void            press(SDL_Scancode _code) { state[_code] = true; }
        void            release(SDL_Scancode _code) { state[_code] = false; }
        const bool*     get() const { return state.data(); }
    };

    constexpr SDL_MouseButtonFlags   kRight = SDL_BUTTON_MASK(SDL_BUTTON_RIGHT);
    constexpr double                 kDt = 1.0 / 60.0;

    // Кадр без мыши и захвата; _position - точка стояния персонажа.
    character::PlayerInput   read(app::PlayerInputReader& _reader, const Keyboard& _keyboard
                                  , const osg::Vec3d& _position = osg::Vec3d()
                                  , const app::MouseFrame& _mouse = {})
    {
        return _reader.read(kDt, _position, _keyboard.get(), _mouse, false, false);
    }

    // Состояние ввода по умолчанию: ничего не нажато.
    void    expectIdle(const character::PlayerInput& _input)
    {
        EXPECT_FALSE(_input.move_forward || _input.move_back || _input.move_left || _input.move_right);
        EXPECT_DOUBLE_EQ(_input.move_up, 0.0);
        EXPECT_DOUBLE_EQ(_input.look_dx, 0.0);
        EXPECT_DOUBLE_EQ(_input.look_dy, 0.0);
        EXPECT_DOUBLE_EQ(_input.mouse_dx, 0.0);
        EXPECT_DOUBLE_EQ(_input.mouse_dy, 0.0);
        EXPECT_DOUBLE_EQ(_input.wheel, 0.0);
        EXPECT_FALSE(_input.aim);
        EXPECT_FALSE(_input.view.has_value());
        EXPECT_FALSE(_input.free_camera);
        EXPECT_FALSE(_input.toggle_rifle);
        EXPECT_FALSE(_input.teleport_to.has_value());
        EXPECT_EQ(_input.gait, character::Gait::walk);
        EXPECT_EQ(_input.action, EUnitMovementStatus::move_stand);
    }
} // namespace

// При зажатой RMB движение мыши за кадр уходит в поворот: dx - вправо, dy - вниз.
TEST(PlayerInput, HeldRightButtonPassesMouseMotion)
{
    app::PlayerInputReader reader;
    const Keyboard keyboard;

    const app::MouseFrame mouse{kRight, 12.5f, -3.0f, 0.0};

    const character::PlayerInput input = read(reader, keyboard, osg::Vec3d(), mouse);

    EXPECT_DOUBLE_EQ(input.look_dx, 12.5);
    EXPECT_DOUBLE_EQ(input.look_dy, -3.0);
    EXPECT_DOUBLE_EQ(input.mouse_dx, 12.5);
    EXPECT_DOUBLE_EQ(input.mouse_dy, -3.0);
    EXPECT_NEAR(input.dt, kDt, 1e-12);
}

// Движение учитывается только при зажатой RMB.
TEST(PlayerInput, MotionIgnoredWithoutRightButton)
{
    app::PlayerInputReader reader;
    const Keyboard keyboard;

    // Нажата другая кнопка.
    const app::MouseFrame mouse{SDL_BUTTON_MASK(SDL_BUTTON_LEFT), 100.0f, 50.0f, 0.0};

    const character::PlayerInput input = read(reader, keyboard, osg::Vec3d(), mouse);

    EXPECT_DOUBLE_EQ(input.look_dx, 0.0);
    EXPECT_DOUBLE_EQ(input.look_dy, 0.0);
    EXPECT_DOUBLE_EQ(input.mouse_dx, 0.0);
    EXPECT_DOUBLE_EQ(input.mouse_dy, 0.0);
}

// Пока ImGui захватил мышь (окно поверх), она не достаётся игроку - ни движение, ни колесо.
TEST(PlayerInput, MouseIgnoredWhileImGuiCapturesIt)
{
    app::PlayerInputReader reader;
    const Keyboard keyboard;

    const app::MouseFrame mouse{kRight, 100.0f, -40.0f, 2.0};

    const character::PlayerInput input = reader.read(kDt, osg::Vec3d(), keyboard.get(), mouse, false, true);

    expectIdle(input);
}

// Колесо за кадр уходит во ввод целиком: масштаб орбиты считает решатель.
TEST(PlayerInput, WheelPassedToInput)
{
    app::PlayerInputReader reader;
    const Keyboard keyboard;

    const app::MouseFrame mouse{0, 0.0f, 0.0f, -2.0};

    const character::PlayerInput input = read(reader, keyboard, osg::Vec3d(), mouse);

    EXPECT_DOUBLE_EQ(input.wheel, -2.0);
}

// Цифры и R, T - фронты: срабатывают в кадре нажатия, при удержании не повторяются.
TEST(PlayerInput, ViewKeysAreEdges)
{
    app::PlayerInputReader reader;
    Keyboard keyboard;

    keyboard.press(SDL_SCANCODE_3);
    std::optional<character::ViewMode> view = read(reader, keyboard).view;
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(*view, character::ViewMode::orbit);

    // Клавиша удерживается: повтора нет.
    view = read(reader, keyboard).view;
    EXPECT_FALSE(view.has_value());

    keyboard.release(SDL_SCANCODE_3);
    expectIdle(read(reader, keyboard));

    keyboard.press(SDL_SCANCODE_1);
    view = read(reader, keyboard).view;
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(*view, character::ViewMode::first_person);

    keyboard.release(SDL_SCANCODE_1);
    read(reader, keyboard);

    // Свободная камера включается так же - один раз на нажатие.
    keyboard.press(SDL_SCANCODE_4);
    EXPECT_TRUE(read(reader, keyboard).free_camera);
    EXPECT_FALSE(read(reader, keyboard).free_camera);
}

// WASD, Shift, R и T; ружьё и телепорт - фронты.
TEST(PlayerInput, MoveAimRifleAndTeleport)
{
    app::PlayerInputReader reader;
    Keyboard keyboard;
    const osg::Vec3d position(2.0, 0.0, 3.0);
    read(reader, keyboard, position);

    keyboard.press(SDL_SCANCODE_W);
    keyboard.press(SDL_SCANCODE_D);
    keyboard.press(SDL_SCANCODE_LSHIFT);

    character::PlayerInput input = read(reader, keyboard, position);
    EXPECT_TRUE(input.move_forward);
    EXPECT_FALSE(input.move_back);
    EXPECT_FALSE(input.move_left);
    EXPECT_TRUE(input.move_right);
    EXPECT_DOUBLE_EQ(input.move_up, 0.0);
    EXPECT_TRUE(input.aim);

    keyboard.press(SDL_SCANCODE_S);
    keyboard.press(SDL_SCANCODE_A);
    keyboard.release(SDL_SCANCODE_W);
    keyboard.release(SDL_SCANCODE_D);
    keyboard.release(SDL_SCANCODE_LSHIFT);
    keyboard.press(SDL_SCANCODE_RSHIFT);
    keyboard.press(SDL_SCANCODE_Q);

    input = read(reader, keyboard, position);
    EXPECT_FALSE(input.move_forward);
    EXPECT_TRUE(input.move_back);
    EXPECT_TRUE(input.move_left);
    EXPECT_FALSE(input.move_right);
    EXPECT_DOUBLE_EQ(input.move_up, -1.0);
    EXPECT_TRUE(input.aim);

    // Ружьё и телепорт - в точку, противоположную точке стояния.
    keyboard.press(SDL_SCANCODE_R);
    keyboard.press(SDL_SCANCODE_T);

    input = read(reader, keyboard, position);
    EXPECT_TRUE(input.toggle_rifle);
    ASSERT_TRUE(input.teleport_to.has_value());
    EXPECT_PRED_FORMAT3(test::VecNear, *input.teleport_to, osg::Vec3d(-2.0, 0.0, -3.0), 1e-12);

    // Клавиши удерживаются: ружьё и телепорт не повторяются, ходьба продолжается.
    input = read(reader, keyboard, position);
    EXPECT_FALSE(input.toggle_rifle);
    EXPECT_FALSE(input.teleport_to.has_value());
    EXPECT_TRUE(input.move_back);
}

// Походка и положения: Space - бег, Ctrl - спринт (вместе с Space - спринт); C - пригнуться,
// X - лечь (вместе с C - пригнуться); отпущено - шаг и стоя.
TEST(PlayerInput, GaitAndPostureKeys)
{
    app::PlayerInputReader reader;
    Keyboard keyboard;
    read(reader, keyboard);

    keyboard.press(SDL_SCANCODE_SPACE);
    character::PlayerInput input = read(reader, keyboard);
    EXPECT_EQ(input.gait, character::Gait::run);
    EXPECT_EQ(input.action, EUnitMovementStatus::move_stand);

    // Ctrl важнее Space: спринт.
    keyboard.press(SDL_SCANCODE_LCTRL);
    input = read(reader, keyboard);
    EXPECT_EQ(input.gait, character::Gait::sprint);

    keyboard.release(SDL_SCANCODE_SPACE);
    input = read(reader, keyboard);
    EXPECT_EQ(input.gait, character::Gait::sprint);

    keyboard.release(SDL_SCANCODE_LCTRL);
    input = read(reader, keyboard);
    EXPECT_EQ(input.gait, character::Gait::walk);

    keyboard.press(SDL_SCANCODE_C);
    input = read(reader, keyboard);
    EXPECT_EQ(input.action, EUnitMovementStatus::move_crouch);

    // C важнее X: пока C нажата, остаётся пригнувшись.
    keyboard.press(SDL_SCANCODE_X);
    input = read(reader, keyboard);
    EXPECT_EQ(input.action, EUnitMovementStatus::move_crouch);

    keyboard.release(SDL_SCANCODE_C);
    input = read(reader, keyboard);
    EXPECT_EQ(input.action, EUnitMovementStatus::move_prone);

    keyboard.release(SDL_SCANCODE_X);
    input = read(reader, keyboard);
    EXPECT_EQ(input.action, EUnitMovementStatus::move_stand);
}

// Пока ImGui захватил клавиатуру (текстовое поле), клавиши игроку не доходят.
TEST(PlayerInput, KeysIgnoredWhileImGuiCapturesKeyboard)
{
    app::PlayerInputReader reader;
    Keyboard keyboard;
    read(reader, keyboard);

    keyboard.press(SDL_SCANCODE_W);
    keyboard.press(SDL_SCANCODE_LSHIFT);
    keyboard.press(SDL_SCANCODE_SPACE);
    keyboard.press(SDL_SCANCODE_C);
    keyboard.press(SDL_SCANCODE_1);
    keyboard.press(SDL_SCANCODE_4);
    keyboard.press(SDL_SCANCODE_R);
    keyboard.press(SDL_SCANCODE_T);

    const character::PlayerInput input = reader.read(kDt, osg::Vec3d(), keyboard.get(), {}, true, false);

    expectIdle(input);

    // Захват снялся: удерживаемые клавиши ходьбы, прицела, походки и положения доходят до игрока,
    // а фронт цифры, свободной камеры, ружья и телепорта уже прошёл мимо.
    const character::PlayerInput after = read(reader, keyboard);
    EXPECT_TRUE(after.move_forward);
    EXPECT_TRUE(after.aim);
    EXPECT_EQ(after.gait, character::Gait::run);
    EXPECT_EQ(after.action, EUnitMovementStatus::move_crouch);
    EXPECT_FALSE(after.view.has_value());
    EXPECT_FALSE(after.free_camera);
    EXPECT_FALSE(after.toggle_rifle);
    EXPECT_FALSE(after.teleport_to.has_value());
}
