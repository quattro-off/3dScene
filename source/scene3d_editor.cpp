// scene3d_editor — та же сцена, что и scene3d (хост scene::Scene: скелет, плагины
// Animation и Ragdoll, док-панель редактора), в игровом режиме — состояние Simulation
// по ТЗ WOS (docs/Character/World_Object_System_Engine_Logic_v0.1.md § 1, § 5):
// контроллеры и физика обновляются, вид даёт камера игрока вместо орбитальной.
// Пока в игровом режиме только персонаж плагина character — игрок с ружьём и его
// камера; загрузка сцены, baseline, Pause и Stop из ТЗ не реализованы.
// Код приложения (CMake: цель scene3d_editor, опция SCENE3D_BUILD_CHARACTER).

#include "scene/Scene.h"
#include "sceneRender.h"

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
// Док-панель редактора: вкладки Animation и Ragdoll; только при собранной
// хотя бы одной подсистеме.
#include "dataDirectories.h"
#include "editorDock.h"
#endif

// Цикл игрока: персонаж и камера модуля character.
#include "cameraStatus.h"
#include "Collision.h"
#include "drawCharacter.h"
#include "playerCamera.h"
#include "playerInput.h"

#include <expected>
#include <iostream>
#include <string>

namespace
{
    const char* const  kHint = "WASD: walk, Space: run, Ctrl: sprint, C: crouch, X: prone | hold RMB: look | "
                               "wheel: orbit zoom | 1 first person, 2 third person, 3 orbit, 4 free camera (WASD/QE) | "
                               "Shift: aim | R: rifle | T: teleport";

    // Препятствия для камеры: пол y = 0 - бесконечная плоскость; зазор камеры над
    // полом меньше радиуса сферы рига (kFloorClearance, playerCamera.h) - иначе
    // лёжа третий вид при взгляде вверх прижимал камеру к голове.
    double      cast_floor(const osg::Vec3d& _from, const osg::Vec3d& _to, double _radius)
    {
        return app::floor_camera_contact(_from, _to, _radius);
    }
}   // namespace

int main()
{
    scene::SceneApp app;
    scene::SceneApp::Config config;
    config.title = "3D scene - character";
    if (!app.Init(config))
        return 1;

    app.SetHint(kHint);

    // Хост сцены: скелет, плагин Ragdoll и стадия update(deltaTime). На старте сцена
    // пуста: скелет загружают в редакторе (GUI v1.0 § 11.3).
    scene::Scene host;
    if (!host.initialize())
    {
        std::cerr << "Failed to initialize the ragdoll plugin\n";
        app.Shutdown();
        return 1;
    }

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
    // Док-панель редактора: вкладки Animation и Ragdoll (GUI v1.0 § 3, § 11).
    app::EditorDock dock(host, app::dataDirectory());
#endif

    // Игрок: персонаж с ружьём и камера модуля character. Персонаж встаёт в начало координат
    // лицом вдоль +X, камера - в третьем виде за спиной. Пол - y = 0; по горизонтали
    // персонаж не ограничен.
    character::PlayerConfig player_config;
    std::expected<character::Player, character::ConfigError> created = character::Player::create(player_config);
    if (!created)
    {
        std::cerr << "Player configuration rejected: " << created.error().field << " " << created.error().reason << '\n';
        host.shutdown();
        app.Shutdown();
        return 1;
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

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
        // Док-панель редактора; в ней же тик источника анимации - до физического шага.
        dock.draw();
#endif

        character::PlayerInput input = reader.read(deltaTime, player.character().position);
        input.cast = cast_floor;

        // Отладочный вывод Locomotion: вход кадра - направление относительно камеры (поза
        // прошлого кадра) и походка; позиция до кадра - чтобы измерить перемещение после него.
        const osg::Vec3d direction = character::move_direction(output.pose, input.move_forward
                                                                , input.move_back, input.move_left, input.move_right);
        const osg::Vec3d before = player.character().position;

        // Кадр игрока: вид, свободная камера, голова, ружьё, ходьба и шаг решателя камеры.
        output = player.update(input);

        // Стадия обновления сцены: шаг физики Ragdoll (позы скелета).
        host.update(deltaTime);

        const osg::Vec3d moved = player.character().position - before;

        // Статус камеры и отладка Locomotion - строки оверлея (cameraStatus.h).
        app.SetStatusLines(app::camera_status_lines(player.rig().save(), output));
        app.SetDebugLines(app::locomotion_debug_lines(player.character(), direction
                                                     , input.gait, input.action, moved));

        app.RenderScene(app::view_from_pose(output.pose), static_cast<float>(output.fovy * app::kDegToRad),
            [&](glscene::Renderer& renderer)
            {
#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
                // Скелет и отладка Ragdoll - как в scene3d: скелет рисуется, только если
                // он загружен; формы тел - по профилю каждого экземпляра.
                dock.drawScene(renderer);
#endif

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

    host.shutdown();
    app.Shutdown();
    return 0;
}
