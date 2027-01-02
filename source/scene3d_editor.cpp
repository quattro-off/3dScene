// scene3d_editor — редактор World Object System (docs/Character/
// World_Object_System_GUI_v0.1.md, World_Object_System_Engine_Logic_v0.1.md): сцена из
// объектов мира (wos::World) с режимами Edit / Simulation / Pause, GUI WOS — панель
// режимов, иерархия, инспектор, статус (source/worldPanel.h), выбор мышью и gizmo,
// файлы сцен. Вкладок Animation и Ragdoll здесь нет: они остаются в scene3d (хост
// scene::Scene).
//
// Камера: вне Simulation — режим свободной камеры рига игрока (WASD/QE — движение,
// обзор за RMB), в Simulation — камера игрока, как в scene3d. Игрок — объект WOS
// «Player» (Character + PlayerController): движением управляет плагин character;
// WOS получает ту же команду (зеркально, через PlayerController) и Transform
// персонажа после каждого подшага (PlayerBinding). Физики ассетов пока нет: тела
// описаны компонентами, их ждёт IPhysicsStep над Jolt.
//
// Код приложения (CMake: цель scene3d_editor; опции SCENE3D_BUILD_CHARACTER и
// SCENE3D_BUILD_WOS).

#include "sceneRender.h"

#include "cameraStatus.h"
#include "dataDirectories.h"
#include "drawCharacter.h"
#include "playerCamera.h"
#include "playerInput.h"
#include "worldEditor.h"
#include "worldPanel.h"
#include "worldViewport.h"

#include "character/Player.h"
#include "wos/Controller.h"
#include "wos/World.h"
#include "wos/WorldObject.h"

#include <osg/mathCompat.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace
{
    using wos::ObjectID;
    using EditorAction = app::WorldEditor::EditorAction;

    const char* const kHintEdit =
        "Free camera: WASD move, Q/E down/up, hold RMB: look | LMB: select, gizmo handle: drag | "
        "1-4: tools, Del: delete, Ctrl+D: duplicate, Ctrl+S / Ctrl+Shift+S: save, Ctrl+O: load | "
        "Space: Play / Resume";
    const char* const kHintSimulation =
        "WASD: walk, Space: run, Ctrl: sprint, C: crouch, X: prone | hold RMB: look | wheel: zoom | "
        "1 first person, 2 third person, 3 orbit, 4 free camera | Shift: aim | R: rifle | T: teleport | "
        "Esc: Pause";

    // Препятствия для камеры: пол y = floor_height — бесконечная плоскость; зазор камеры
    // над полом меньше радиуса сферы рига (kFloorClearance, playerCamera.h).
    double cast_floor(const osg::Vec3d& from, const osg::Vec3d& to, double radius)
    {
        return app::floor_camera_contact(from, to, radius);
    }

    // --- Привязка персонажа игрока --------------------------------------------------------------

    // Объект WOS «Player» ↔ character::Player плагина. Как физический шаг WOS после
    // каждого подшага переносит позу персонажа плагина в Transform объекта; изменение
    // Transform редактором или восстановление (Stop, Load, Play) переносятся в
    // персонаж плагина: он встаёт в точку и разворачивается по yaw.
    class PlayerBinding final : public wos::IPhysicsStep
    {
    public:
        ObjectID boundId = ObjectID::invalid();
        character::Player* player = nullptr;

        // Поза персонажа изменена извне: камере нужен телепорт (приложение забирает флаг).
        bool teleportRequested = false;

        // Ставит персонаж плагина по Transform объекта игрока.
        void sync(const wos::Transform& transform)
        {
            if (player == nullptr)
                return;
            constexpr double kDegToRad = std::numbers::pi / 180.0;

            character::Character& character = player->character();
            character.position = transform.position;
            character.position[1] = character.floor_height;     // ноги на полу
            character.yaw = osg::eulerFromMatrix(transform.matrix()).x * kDegToRad;
            character.head_yaw = 0.0;
            character.locomotion.stop();
            teleportRequested = true;
        }

        void objectAdded(wos::WorldObject& object) override { objectModified(object); }

        void objectModified(wos::WorldObject& object) override
        {
            if (object.id() == boundId)
                sync(object.transform());
        }

        void step(wos::World& world, double /*fixedDeltaTime*/) override
        {
            wos::WorldObject* object = world.find(boundId);
            if (object == nullptr || player == nullptr)
                return;
            // Ориентация персонажа — рамка корпуса (yaw), голова в Transform не участвует.
            const character::Character& character = player->character();
            wos::Transform& transform = object->transform();
            transform.position = character.position;
            transform.rotation = osg::quatFromMatrix(character.frame());
        }
    };

    // Та же команда игрока — в контроллер WOS (Classes § 5.1): направление относительно
    // камеры, походка, положение и поворот взгляда за кадр (рад).
    void mirror_command(wos::World& world, ObjectID playerId, const character::PlayerInput& input,
                        double lookSensitivity, double sensitivity)
    {
        wos::Character* character = world.findAs<wos::Character>(playerId);
        if (character == nullptr)
            return;
        auto* controller = dynamic_cast<wos::PlayerController*>(&character->controller());
        if (controller == nullptr)
            return;

        wos::PlayerInputFrame frame;
        frame.moveForward = input.move_forward;
        frame.moveBack = input.move_back;
        frame.moveLeft = input.move_left;
        frame.moveRight = input.move_right;
        frame.gait = input.gait == character::Gait::sprint ? wos::Gait::Sprint
                   : input.gait == character::Gait::run ? wos::Gait::Run
                   : input.gait == character::Gait::slow ? wos::Gait::Slow : wos::Gait::Walk;
        frame.posture = input.action == EUnitMovementStatus::move_crouch ? wos::Posture::Crouch
                      : input.action == EUnitMovementStatus::move_prone ? wos::Posture::Prone
                                                                        : wos::Posture::Stand;
        frame.lookYaw = input.look_dx * lookSensitivity * sensitivity;
        frame.lookPitch = -input.look_dy * lookSensitivity * sensitivity;
        controller->setInput(frame);
    }

    // --- Горячие клавиши редактора (GUI v0.1 § 13) ------------------------------------------------

    class Hotkeys
    {
    public:
        // Действие по нажатию клавиши за кадр; ImGui захватил клавиатуру (текстовое
        // поле) — нет. В Simulation Space занят бегом игрока: Pause — клавишей Esc.
        std::optional<EditorAction> read(wos::SceneMode mode)
        {
            const ImGuiIO& io = ImGui::GetIO();
            const bool* keyboard = SDL_GetKeyboardState(nullptr);
            std::optional<EditorAction> action;

            if (!io.WantCaptureKeyboard)
            {
                const auto pressed = [keyboard, this](SDL_Scancode code)
                {
                    return keyboard[code] && !down_[static_cast<size_t>(code)];
                };
                const bool ctrl = keyboard[SDL_SCANCODE_LCTRL] || keyboard[SDL_SCANCODE_RCTRL];
                const bool shift = keyboard[SDL_SCANCODE_LSHIFT] || keyboard[SDL_SCANCODE_RSHIFT];

                switch (mode)
                {
                case wos::SceneMode::Edit:
                case wos::SceneMode::Pause:
                    if (pressed(SDL_SCANCODE_1)) action = EditorAction::ToolSelect;
                    else if (pressed(SDL_SCANCODE_2)) action = EditorAction::ToolMove;
                    else if (pressed(SDL_SCANCODE_3)) action = EditorAction::ToolRotate;
                    else if (pressed(SDL_SCANCODE_4)) action = EditorAction::ToolScale;
                    else if (ctrl && pressed(SDL_SCANCODE_D)) action = EditorAction::Duplicate;
                    else if (pressed(SDL_SCANCODE_DELETE)) action = EditorAction::Delete;
                    else if (ctrl && shift && pressed(SDL_SCANCODE_S)) action = EditorAction::SaveAs;
                    else if (ctrl && pressed(SDL_SCANCODE_S)) action = EditorAction::Save;
                    else if (ctrl && pressed(SDL_SCANCODE_O)) action = EditorAction::Load;
                    else if (pressed(SDL_SCANCODE_SPACE))
                        action = mode == wos::SceneMode::Edit ? EditorAction::Play : EditorAction::Resume;
                    break;
                case wos::SceneMode::Simulation:
                    if (pressed(SDL_SCANCODE_ESCAPE))
                        action = EditorAction::Pause;
                    break;
                }
            }

            for (size_t index = 0; index < down_.size(); ++index)
                down_[index] = keyboard[index] != false;
            return action;
        }

    private:
        std::array<bool, SDL_SCANCODE_COUNT> down_{};
    };

    // Поза камеры фокуса: объект в центре кадра с расстояния, зависящего от его размеров.
    osg::Matrixd focus_pose(const wos::WorldObject& object)
    {
        constexpr double kDegToRad = std::numbers::pi / 180.0;

        const osg::Vec3d& target = object.transform().position;
        const double distance = std::max(3.0, 2.5 * osg::Vec3d(object.transform().scale.x,
                                                               object.transform().scale.y,
                                                               object.transform().scale.z).length());
        const osg::Vec3d eye = target + osg::Vec3d(-distance * 0.8, distance * 0.5, distance * 0.6);
        osg::Vec3d direction = target - eye;
        direction.normalize();
        const double yaw = std::atan2(direction.z(), direction.x()) / kDegToRad;
        const double pitch = std::asin(std::clamp(direction.y(), -1.0, 1.0)) / kDegToRad;
        return osg::matrixFromEuler(eye.x(), eye.y(), eye.z(), yaw, pitch, 0.0);
    }
} // namespace

int main()
{
    scene::SceneApp app;
    scene::SceneApp::Config config;
    config.title = "3D scene - editor";
    if (!app.Init(config))
        return 1;

    // Редактор WOS: мир, выделение, инструменты, команды режимов, файлы сцен. Файлы —
    // в scenes/ каталога данных приложения (dataDirectories.h).
    const std::string scenesDirectory =
        (std::filesystem::path(app::dataDirectory()) / app::kScenesDirectory).string();
    app::WorldEditor editor(scenesDirectory);
    app::WorldPanel panel(editor);
    wos::World& world = editor.world();

    // Игрок: персонаж с ружьём и камера модуля character. Пол — y = floor_height сцены;
    // по горизонтали персонаж не ограничен.
    character::PlayerConfig playerConfig;
    std::expected<character::Player, character::ConfigError> created = character::Player::create(playerConfig);
    if (!created)
    {
        std::cerr << "Player configuration rejected: " << created.error().field << " " << created.error().reason << '\n';
        app.Shutdown();
        return 1;
    }
    character::Player& player = *created;
    player.character().floor_half_size = 1000.0;

    PlayerBinding binding;
    binding.player = &player;
    binding.boundId = editor.playerCharacter();
    world.setPhysics(&binding);             // объекты мира привязка получает через objectAdded
    binding.teleportRequested = false;      // стартовая поза персонажа уже согласована со сценой

    app::PlayerInputReader reader;
    Hotkeys hotkeys;
    character::PlayerOutput output = player.output();
    wos::SceneMode previousMode = editor.mode();
    bool viewportDragging = false;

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

        // Шаг кадра — по монотонному таймеру SDL, в секундах.
        const Uint64 frameTicks = SDL_GetTicksNS();
        const double deltaTime = static_cast<double>(frameTicks - previousFrameTicks) * 1.0e-9;
        previousFrameTicks = frameTicks;

        app.BeginFrame();
        const ImGuiIO& io = ImGui::GetIO();

        // GUI WOS: меню, тулбар режимов, вкладка World, модальные окна.
        panel.draw();

        // Высота пола сцены — персонажу плагина.
        player.set_floor_height(world.floorHeight());

        // Привязка игрока: объект мог смениться (Load, New Scene) или его Transform
        // восстановлен (Stop, Play) — персонаж плагина переставляется, камера — телепортом.
        const ObjectID playerId = editor.playerCharacter();
        if (playerId != binding.boundId)
        {
            binding.boundId = playerId;
            if (const wos::WorldObject* object = world.find(playerId))
                binding.sync(object->transform());
        }
        if (binding.teleportRequested)
        {
            binding.teleportRequested = false;
            player.rig().teleport(player.character().head());
        }

        // Фокус: свободная камера подъезжает к выделенному объекту (GUI § 5).
        if (const ObjectID focus = editor.takeFocusRequest(); focus.isValid())
        {
            if (const wos::WorldObject* object = world.find(focus))
                player.rig().set_panel_target(focus_pose(*object));
        }

        // Горячие клавиши — по режиму до обработки ввода игрока.
        if (const std::optional<EditorAction> action = hotkeys.read(editor.mode()))
            static_cast<void>(editor.perform(*action));

        // --- Ввод игрока и взаимодействие с viewport --------------------------------------------
        const wos::SceneMode mode = editor.mode();
        const bool simulation = mode == wos::SceneMode::Simulation;
        const bool enteredSimulation = simulation && previousMode != wos::SceneMode::Simulation;
        previousMode = mode;

        character::PlayerInput input;
        input.dt = deltaTime;
        if (simulation)
        {
            // Игровой ввод, как в scene3d; при входе в Simulation камера возвращается к
            // персонажу из свободной камеры (вид — прежний вид игрока).
            input = reader.read(deltaTime, player.character().position);
            input.cast = cast_floor;
            if (enteredSimulation)
                input.view = player.view();

            // Мёртвый игрок не двигается и не управляет камерой головы.
            const wos::Character* character = world.findAs<wos::Character>(binding.boundId);
            const bool alive = character != nullptr && character->isAlive();
            if (!alive)
            {
                input.move_forward = input.move_back = input.move_left = input.move_right = false;
                input.move_up = 0.0;
                input.look_dx = input.look_dy = 0.0;
                input.teleport_to.reset();
            }
            mirror_command(world, binding.boundId, input, playerConfig.look_sensitivity, output.sensitivity);
        }
        else
        {
            // Режим свободной камеры: тот же читатель (WASD/QE, обзор за RMB вне ImGui);
            // виды, ружьё и телепорт персонажа здесь не действуют.
            input = reader.read(deltaTime, player.character().position);
            input.view.reset();
            input.free_camera = true;
            input.toggle_rifle = false;
            input.teleport_to.reset();
            input.aim = false;
        }

        // Viewport: кадр прошлого кадра (то, что видит пользователь), мышь в пикселях кадра.
        const app::worlddraw::ViewFrame frame{output.pose, output.fovy,
                                         io.DisplaySize.x * io.DisplayFramebufferScale.x,
                                         io.DisplaySize.y * io.DisplayFramebufferScale.y};
        const float mouseX = io.MousePos.x * io.DisplayFramebufferScale.x;
        const float mouseY = io.MousePos.y * io.DisplayFramebufferScale.y;
        if (!simulation)
        {
            // Начало перетаскивания — щелчок вне окон ImGui; дальше кнопка держится,
            // даже если курсор уйдёт на панель.
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.WantCaptureMouse)
            {
                viewportDragging = true;
                editor.viewportPress(frame, mouseX, mouseY);
            }
            if (viewportDragging || !io.WantCaptureMouse)
                editor.viewportMove(frame, mouseX, mouseY);
            if (viewportDragging && !io.MouseDown[ImGuiMouseButton_Left])
            {
                viewportDragging = false;
                editor.viewportRelease();
            }
        }

        // Кадр игрока: вид, свободная камера, голова, ружьё, ходьба и шаг решателя камеры.
        const osg::Vec3d direction = character::move_direction(output.pose, input.move_forward,
                                                                input.move_back, input.move_left,
                                                                input.move_right);
        const osg::Vec3d before = player.character().position;
        output = player.update(input);

        // Кадр мира: контроллеры → привязка (Transform игрока) → урон → очередь
        // создания/удаления; действует только в Simulation (Engine_Logic § 5.1).
        world.frame(deltaTime);

        // Подсказка, статус и отладка — по режиму.
        app.SetHint(simulation ? kHintSimulation : kHintEdit);
        std::vector<std::string> status{editor.statusLine()};
        std::vector<std::string> debug;
        if (simulation)
        {
            const osg::Vec3d moved = player.character().position - before;
            const auto camera = app::camera_status_lines(player.rig().save(), output);
            status.insert(status.end(), camera.begin(), camera.end());
            debug = app::locomotion_debug_lines(player.character(), direction, input.gait, input.action, moved);
        }
        app.SetStatusLines(status);
        app.SetDebugLines(debug);

        app.RenderScene(app::view_from_pose(output.pose), static_cast<float>(output.fovy * app::kDegToRad),
                        static_cast<float>(world.floorHeight()),
                        [&](glscene::Renderer& renderer)
            {
                // Объекты — прокси по коллизионным фигурам; игрок — моделью плагина.
                std::vector<wos::WorldObject*> objects;
                world.enumerate(objects);
                for (wos::WorldObject* object : objects)
                {
                    const bool selected = object->id() == editor.selected();
                    if (object->id() == binding.boundId)
                    {
                        if (selected)
                            app::worlddraw::drawSelectionWire(renderer, *object);
                        continue;
                    }
                    app::worlddraw::drawObject(renderer, *object, selected);
                }

                // В первом виде камера в голове: тело скрыто.
                if (!output.hide_body)
                    app::draw_character(renderer, player.character());

                // Оружие от первого лица — отдельным проходом, пока тело скрыто и ружьё
                // у плеча.
                if (output.hide_body && player.character().rifle == character::RifleMode::at_shoulder)
                    app::draw_weapon(renderer, player.weapon(), output.weapon_fov, output.pose,
                                     player.character().head());

                // Gizmo и подпись выделенного — только при редактировании (GUI § 5).
                if (editor.canEdit())
                {
                    const wos::WorldObject* selected = world.find(editor.selected());
                    if (selected != nullptr)
                    {
                        app::worlddraw::drawGizmo(renderer, frame, selected->transform().position, editor.tool(),
                                             editor.hoveredAxis());
                        app::worlddraw::drawObjectLabel(renderer, *selected, app::worlddraw::objectTop(*selected));
                    }
                }
            });
        app.Present();
    }

    world.setPhysics(nullptr);
    app.Shutdown();
    return 0;
}
