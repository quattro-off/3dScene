#include "skeleton.h"
#include "drawSkeleton.h"
#include "sceneRender.h"

#include <iostream>

#if defined(SCENE3D_BUILD_CHARACTER)
// Цикл игрока: камера модуля character вместо орбитальной камеры (CMake: SCENE3D_BUILD_CHARACTER).
#include "Collision.h"
#include "playerCamera.h"
#include "playerInput.h"

namespace
{
    // Вертикальный угол обзора игрока - в градусах (character::PlayerOutput::fovy), рендереру - в радианах.
    constexpr double   kDegToRad = 1.7453292519943295769236907684889e-2;

    // Ружьё за спиной или у плеча переключается, но в этой сцене модель персонажа не рисуется:
    // бэкенд отрисовки боксов остался в smoothCamera. Смена видна только в камере прицела.
    const char* const  kHint = "WASD: walk | hold RMB: look | wheel: orbit zoom | 1 first person, 2 third person, "
                               "3 orbit, 4 free camera (WASD/QE) | Shift: aim | R: rifle | T: teleport";

    // Препятствия для камеры: пол y = 0 - бесконечная плоскость.
    double      cast_floor(const osg::Vec3d& _from, const osg::Vec3d& _to, double _radius)
    {
        return character::terrain_contact(_from, _to, 0.0, _radius);
    }

    // Кадр: ввод игрока, шаг игрока (персонаж и камера), отрисовка скелета с его камеры.
    bool        run_player(skel::Skeleton& _skeleton)
    {
        scene::SceneApp app;
        scene::SceneApp::Config config;
        config.title = "3D scene - skeleton and player";
        if (!app.Init(config))
            return false;

        app.SetHint(kHint);

        // Игрок: персонаж без модели, камера модуля character. Пол - y = 0; по горизонтали персонаж не ограничен.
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

        // Игрок встаёт в четырёх метрах перед скелетом: третий вид показывает скелет из-за спины персонажа.
        {
            character::PlayerInput start;
            start.teleport_to = osg::Vec3d(-4.0, 0.0, 0.0);
            player.update(start);
        }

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
            const character::PlayerOutput output = player.update(input);

            app.RenderScene(app::view_from_pose(output.pose), static_cast<float>(output.fovy * kDegToRad),
                            [&_skeleton](glscene::Renderer& renderer)
                            {
                                DrawSkeleton(renderer, _skeleton);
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
    skel::Skeleton sk;
    const ed::string skeletonFile = "../skeleton.xml";
    if (!sk.load(skeletonFile))
    {
        std::cerr << "Failed to load skeleton: " << skeletonFile
                  << " (start the program from the build directory)\n";
        return 1;
    }

    // false - окно или контекст OpenGL 3.3 создать не удалось.
#if defined(SCENE3D_BUILD_CHARACTER)
    return run_player(sk) ? 0 : 1;
#else
    return RunSceneDemo(
        [&](glscene::Renderer& renderer)
        {
            DrawSkeleton(renderer, sk);
        }
    ) ? 0 : 1;
#endif
}
