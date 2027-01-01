#include "skeleton.h"
#include "drawSkeleton.h"
#include "scene/Scene.h"
#include "sceneRender.h"
#include "dataDirectories.h"

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
#include "editorPanel.h"
#endif
#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdollDebugDraw.h"
#include "ragdollPanel.h"
#include "ragdoll/iRagdollPlugin.h"
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
#include "animationPanel.h"
#endif

#if defined(SCENE3D_BUILD_CHARACTER)
// Цикл игрока: персонаж и камера модуля character (CMake: SCENE3D_BUILD_CHARACTER).
#include "cameraStatus.h"
#include "Collision.h"
#include "drawCharacter.h"
#include "playerCamera.h"
#include "playerInput.h"
#endif

#include <filesystem>
#include <iostream>
#include <string>

namespace
{
    // Каталог данных приложения — над каталогом исполняемого файла (build/):
    // animations/ (skeleton.xml, клипы, бленд-спейсы) и plugins/ragdoll/profiles/.
    // SDL_GetBasePath() возвращает путь с конечным разделителем и владеет им сам.
    std::string dataDirectory()
    {
        const char* base = SDL_GetBasePath();
        if (base == nullptr)
            return std::string();
        const std::filesystem::path executableDirectory(base);
        return executableDirectory.parent_path().parent_path().string();
    }

#if defined(SCENE3D_BUILD_ANIMATION)
    // Каталог данных анимации — animations/ в каталоге данных приложения:
    // skeleton.xml, клипы *.anim и бленд-спейсы *.lua. Отсюда вкладка Animation
    // берёт список файлов скелета до первой загрузки.
    std::string animationDirectory(const std::string& dataDirectory)
    {
        if (dataDirectory.empty())
            return std::string();
        return (std::filesystem::path(dataDirectory) / app::kAnimationsDirectory).string();
    }
#endif

#if defined(SCENE3D_BUILD_CHARACTER)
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

    // Кадр: панель редактора, ввод игрока, шаг игрока (персонаж и камера), обновление
    // сцены (физика Ragdoll), отрисовка персонажа с его камеры - плюс скелет и отладка
    // Ragdoll. Вид даёт камера игрока (орбитальная - один из её видов); сцена рисуется
    // в мировых осях. Цикл собирает кадры из тех же частей SceneApp, что и RunSceneDemo.
    bool        run_player()
    {
        scene::SceneApp app;
        scene::SceneApp::Config config;
        config.title = "3D scene - character";
        if (!app.Init(config))
            return false;

        app.SetHint(kHint);

        // Хост сцены: скелет, плагин Ragdoll и стадия update(deltaTime). На старте сцена
        // пуста: скелет загружают в редакторе (GUI v1.0 § 11.3).
        scene::Scene host;
        if (!host.initialize())
        {
            std::cerr << "Failed to initialize the ragdoll plugin\n";
            app.Shutdown();
            return false;
        }

        const std::string data = dataDirectory();

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
        // Док-панель редактора: вкладки Animation и Ragdoll (GUI v1.0 § 3, § 11).
        app::EditorPanel editor{host};
#if defined(SCENE3D_BUILD_RAGDOLL)
        app::RagdollPanel ragdoll{host, data};
        editor.attachRagdollPanel(ragdoll);
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
        app::AnimationPanel animation{host, animationDirectory(data)};
#if defined(SCENE3D_BUILD_RAGDOLL)
        animation.attachRagdollPanel(ragdoll);
#endif
        editor.attachAnimationPanel(animation);
#endif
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

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
            editor.draw();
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
                    // Скелет и отладка Ragdoll: скелет рисуется, только если он загружен;
                    // формы тел - по профилю каждого экземпляра.
                    if (host.skeletonCount() > 0)
                        DrawSkeleton(renderer, *host.skeleton(0));
#if defined(SCENE3D_BUILD_RAGDOLL)
                    app::DrawRagdollDebug(renderer, ragdoll.debugData(), ragdoll.settings(),
                                          ragdoll.bodyGeometry());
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
        return true;
    }
#endif
}   // namespace

int main()
{
#if defined(SCENE3D_BUILD_CHARACTER)
    // Цикл игрока: хост сцены, персонаж с ружьём и его камера, панели редактора.
    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return run_player() ? 0 : 1;
#else
    // Хост сцены: скелет, плагин Ragdoll и стадия update(deltaTime) цикла.
    // На старте сцена пуста: скелет не загружается автоматически — его
    // загружают в редакторе (GUI v1.0 § 11.3).
    scene::Scene host;

    if (!host.initialize())
    {
        std::cerr << "Failed to initialize the ragdoll plugin\n";
        return 1;
    }

    const std::string data = dataDirectory();

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
    // Док-панель редактора: вкладки Animation и Ragdoll (GUI v1.0 § 3, § 11).
    app::EditorPanel editor{host};
#if defined(SCENE3D_BUILD_RAGDOLL)
    app::RagdollPanel ragdoll{host, data};
    editor.attachRagdollPanel(ragdoll);
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
    app::AnimationPanel animation{host, animationDirectory(data)};
#if defined(SCENE3D_BUILD_RAGDOLL)
    animation.attachRagdollPanel(ragdoll);
#endif
    editor.attachAnimationPanel(animation);
#endif

    // guiCallback.Draw() вызывается без аргументов: док сам достаёт плагин
    // и источник анимации из хоста.
    struct EditorCallback
    {
        app::EditorPanel& editor;
        void Draw() {
                editor.draw();
        }
    };
    EditorCallback gui{editor};

    // Скелет и отладочная отрисовка Ragdoll: скелет рисуется, только если он
    // загружен; формы тел — по профилю каждого экземпляра.
    const auto drawScene = [&](glscene::Renderer& renderer)
    {
        if (host.skeletonCount() > 0)
            DrawSkeleton(renderer, *host.skeleton(0));
#if defined(SCENE3D_BUILD_RAGDOLL)
        app::DrawRagdollDebug(renderer, ragdoll.debugData(), ragdoll.settings(),
                              ragdoll.bodyGeometry());
#endif
    };
    const auto updateScene = [&](double deltaTime)
    {
        host.update(deltaTime);
    };

    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo(drawScene, gui, updateScene) ? 0 : 1;
#else
    // Без плагинов скелет загрузить некому: сцена остаётся пустой.
    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo(
        [&](glscene::Renderer& renderer)
        {
            if (host.skeletonCount() > 0)
                DrawSkeleton(renderer, *host.skeleton(0));
        },
        NoPanel{},
        [&](double deltaTime)
        {
            host.update(deltaTime);
        }
    ) ? 0 : 1;
#endif
#endif
}