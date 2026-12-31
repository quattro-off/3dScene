#include "sceneRender.h"

#include <iostream>

#if defined(SCENE3D_BUILD_CHARACTER)
// Цикл игрока: персонаж и камера модуля character (CMake: SCENE3D_BUILD_CHARACTER).
#include "cameraStatus.h"
#include "Collision.h"
#include "drawCharacter.h"
#include "playerCamera.h"
#include "playerInput.h"

namespace
{
    const char* const  kHint = "WASD: walk, Space: run, Ctrl: sprint, C: crouch, X: prone | hold RMB: look | "
                               "wheel: orbit zoom | 1 first person, 2 third person, 3 orbit, 4 free camera (WASD/QE) | "
                               "Shift: aim | R: rifle | T: teleport";

    // Препятствия для камеры: пол y = 0 - бесконечная плоскость.
    double      cast_floor(const osg::Vec3d& _from, const osg::Vec3d& _to, double _radius)
    {
        return character::terrain_contact(_from, _to, 0.0, _radius);
    }

    // Кадр: ввод игрока, шаг игрока (персонаж и камера), отрисовка персонажа с его камеры.
    bool        run_player()
    {
        scene::SceneApp app;
        scene::SceneApp::Config config;
        config.title = "3D scene - character";
        if (!app.Init(config))
            return false;

        app.SetHint(kHint);

        // Игрок: персонаж с ружьём и камера модуля character. Персонаж встаёт в начало координат
        // лицом вдоль +X, камера - в третьем виде за спиной. Пол - y = 0; по горизонтали персонаж
        // не ограничен.
        character::PlayerConfig player_config;
        std::expected<character::Player, character::ConfigError> created = character::Player::create(player_config);
        if (!created)
        {
            std::cerr << "Player configuration rejected: " << created.error().field << " " << created.error().reason << '\n';
            app.Shutdown();
            return false;
        }

        character::Player& player = *created;
        player.character().floor_half_size = 1000.0;

        // Выход первого кадра получен при создании игрока: персонаж ходит относительно камеры.
        character::PlayerOutput output = player.output();

        app::PlayerInputReader reader;
        Uint64 previousFrameTicks = SDL_GetTicksNS();
        while (app.PollEvents())
        {
            if (app.IsMinimized())
            {
                SDL_Delay(10);
                // Время свёртки в шаг кадра после разворота не входит.
                previousFrameTicks = SDL_GetTicksNS();
                continue;
            }

            // Шаг кадра - по монотонному таймеру SDL, в секундах.
            const Uint64 frameTicks = SDL_GetTicksNS();
            const double deltaTime = static_cast<double>(frameTicks - previousFrameTicks) * 1.0e-9;
            previousFrameTicks = frameTicks;

            app.BeginFrame();

            character::PlayerInput input = reader.read(deltaTime, player.character().position);
            input.cast = cast_floor;

            // Отладочный вывод Locomotion: вход кадра - направление относительно камеры (поза
            // прошлого кадра) и походка; позиция до кадра - чтобы измерить перемещение после него.
            const osg::Vec3d direction = character::move_direction(output.pose, input.move_forward
                                                                , input.move_back, input.move_left, input.move_right);
            const osg::Vec3d before = player.character().position;

            // Кадр игрока: вид, свободная камера, голова, ружьё, ходьба и шаг решателя камеры.
            output = player.update(input);

            const osg::Vec3d moved = player.character().position - before;

            // Статус камеры и отладка Locomotion - строки оверлея (cameraStatus.h).
            app.SetStatusLines(app::camera_status_lines(player.rig().save(), output));
            app.SetDebugLines(app::locomotion_debug_lines(player.character(), direction
                                                         , input.gait, input.action, moved));

            app.RenderScene(app::view_from_pose(output.pose), static_cast<float>(output.fovy * app::kDegToRad),
                            [&player, &output](glscene::Renderer& renderer)
                            {
                                // В первом виде камера в голове: тело скрыто.
                                if (!output.hide_body)
                                    app::draw_character(renderer, player.character());

                                // Оружие от первого лица - отдельным проходом, пока тело скрыто и ружьё
                                // у плеча; за спиной его не видно.
                                if (output.hide_body && player.character().rifle == character::RifleMode::at_shoulder)
                                    app::draw_weapon(renderer, player.weapon(), output.weapon_fov
                                                     , output.pose, player.character().head());
                            });
            app.Present();
        }

        app.Shutdown();
        return true;
    }
}   // namespace
#endif

int main()
{
    // false - окно или контекст OpenGL 3.3 создать не удалось.
#if defined(SCENE3D_BUILD_CHARACTER)
    return run_player() ? 0 : 1;
#else
    // Без модуля character - пустая сцена (сетка) с орбитальной камерой.
    return RunSceneDemo([](glscene::Renderer&) {}) ? 0 : 1;
#endif
}
