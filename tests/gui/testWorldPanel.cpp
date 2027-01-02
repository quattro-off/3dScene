#include "testGuiUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include <osg/mathCompat.h>

#include "imgui.h"
#include "worldEditor.h"
#include "worldPanel.h"
#include "worldViewport.h"

#include "wos/SceneFile.h"
#include "wos/WorldObject.h"

// Редактор WOS (docs/Character/World_Object_System_GUI_v0.1.md): app::WorldEditor —
// логика редактора над wos::World (новая сцена, загрузка, создание, дублирование,
// удаление, переименование, сброс Transform, режимы с подтверждениями, файлы сцен,
// доступность команд по матрице § 4); app::WorldPanel — меню, тулбар режимов, вкладка
// World и модальные окна с headless ImGui (строки иерархии и кнопки — белый ящик
// SCENE3D_GUI_TESTS, щелчки — события мыши ImGui); app::worlddraw — математика
// viewport (лучи, пересечения, gizmo).
//
// Сцена-образец — scenes/sample.xml каталога данных приложения (test::dataDirectory()).

namespace
{
    using WorldEditor = app::WorldEditor;
    using Action = WorldEditor::EditorAction;
    using Result = WorldEditor::CommandResult;
    using Confirmation = WorldEditor::Confirmation;
    using FileDialog = WorldEditor::FileDialog;
    using app::worlddraw::GizmoAxis;
    using app::worlddraw::Tool;
    using app::worlddraw::ViewFrame;
    using Row = app::WorldPanel::TreeRow;
    using wos::ObjectID;

    const double kTanHalfFovy = std::tan(std::numbers::pi / 6.0);   // fovy 60°
    // Пикселей на метр на глубине 10 м при кадре 1600×900 и fovy 60°.
    const double kPixelsPerMeter = 900.0 / (20.0 * kTanHalfFovy);
    // Длина рукояти gizmo (м) на глубине 10 м: 18 % высоты кадра.
    const double kGizmoLength = 0.18 * 900.0 / kPixelsPerMeter;

    std::string scenesDirectory()
    {
        return (std::filesystem::path(test::dataDirectory()) / "scenes").string();
    }

    std::string sampleScenePath()
    {
        return (std::filesystem::path(scenesDirectory()) / "sample.xml").string();
    }

    // Временный файл сцены в рабочем каталоге тестов; удаляется в деструкторе.
    class TempSceneFile
    {
    public:
        explicit TempSceneFile(const std::string& name) : path_(name) { remove(); }
        ~TempSceneFile() { remove(); }
        const std::string& path() const { return path_; }

    private:
        void remove()
        {
            std::error_code code;
            std::filesystem::remove(path_, code);
        }
        std::string path_;
    };

    // Камера в точке eye, смотрит вдоль +X (поза проекта: X — вперёд, Y — вверх,
    // Z — вправо); кадр 1600×900, fovy 60°.
    ViewFrame cameraLookingAlongX(const osg::Vec3d& eye)
    {
        ViewFrame view;
        view.pose = osg::matrixFromEuler(eye[0], eye[1], eye[2], 0.0, 0.0, 0.0);
        view.fovy = 60.0;
        view.width = 1600.0f;
        view.height = 900.0f;
        return view;
    }

    osg::Vec2d center(const Row& row)
    {
        return osg::Vec2d((row.minX + row.maxX) * 0.5, (row.minY + row.maxY) * 0.5);
    }

    bool nearVector(const osg::Vec3d& actual, const osg::Vec3d& expected, double tolerance = 1e-9)
    {
        return (actual - expected).length() <= tolerance;
    }

    // --- Логика редактора ----------------------------------------------------------------------

    class EditorTest : public ::testing::Test
    {
    protected:
        WorldEditor editor{scenesDirectory()};

        bool loadSample()
        {
            return editor.loadScene(sampleScenePath());
        }

        const wos::WorldObject* player() const { return editor.world().find(editor.playerCharacter()); }
    };

    TEST_F(EditorTest, NewSceneStartsWithPlayer)
    {
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
        EXPECT_FALSE(editor.isDirty());
        EXPECT_EQ(editor.world().objectCount(), 1u);
        EXPECT_TRUE(editor.playerCharacter().isValid());
        ASSERT_NE(player(), nullptr);
        EXPECT_EQ(player()->name(), "Player");
        EXPECT_EQ(player()->category(), wos::ObjectCategory::Character);
        EXPECT_EQ(static_cast<const wos::Character*>(player())->controller().kind(), wos::ControllerKind::Player);
        EXPECT_EQ(editor.selected(), editor.playerCharacter());
        EXPECT_EQ(editor.sceneName(), "новая сцена");
        EXPECT_EQ(editor.message(), "Новая сцена");
        EXPECT_EQ(editor.statusLine(), "Edit · новая сцена · Characters 1 · Physical 0 · Static 0 · Structural 0");
    }

    TEST_F(EditorTest, LoadsSampleSceneWithIdsFromFile)
    {
        ASSERT_TRUE(loadSample()) << editor.message();
        EXPECT_EQ(editor.world().objectCount(), 5u);
        EXPECT_EQ(editor.sceneName(), "sample.xml");
        EXPECT_EQ(editor.world().scenePath(), sampleScenePath());
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
        EXPECT_FALSE(editor.isDirty());

        const wos::WorldObject* playerObject = editor.world().find(ObjectID::of(1));
        ASSERT_NE(playerObject, nullptr);
        EXPECT_EQ(playerObject->name(), "Player");
        EXPECT_EQ(editor.playerCharacter(), ObjectID::of(1));
        const wos::WorldObject* hangar = editor.world().find(ObjectID::of(5));
        ASSERT_NE(hangar, nullptr);
        EXPECT_EQ(hangar->name(), "Hangar");
        EXPECT_EQ(hangar->category(), wos::ObjectCategory::StructuralAsset);

        const WorldEditor::Counts counts = editor.counts();
        EXPECT_EQ(counts.characters, 1u);
        EXPECT_EQ(counts.physical, 2u);
        EXPECT_EQ(counts.staticAssets, 1u);
        EXPECT_EQ(counts.structural, 1u);
        EXPECT_EQ(counts.total(), 5u);
        EXPECT_EQ(editor.message(), "Сцена загружена: sample.xml (5 объектов)");
    }

    TEST_F(EditorTest, LoadFailureKeepsCurrentScene)
    {
        const ObjectID created = editor.createDefault(wos::ObjectCategory::PhysicalAsset);
        ASSERT_TRUE(created.isValid());
        EXPECT_FALSE(editor.loadScene((std::filesystem::path(scenesDirectory()) / "missing.xml").string()));
        EXPECT_EQ(editor.world().objectCount(), 2u);
        EXPECT_TRUE(editor.world().find(created) != nullptr);
        EXPECT_NE(editor.message().find("Сцена не загружена"), std::string::npos);
        EXPECT_FALSE(editor.journal().empty());
        EXPECT_EQ(editor.world().scenePath(), "");
    }

    TEST_F(EditorTest, SceneFilesListAndPathResolution)
    {
        const std::vector<std::string> files = editor.sceneFiles();
        EXPECT_NE(std::find(files.begin(), files.end(), sampleScenePath()), files.end());
        EXPECT_EQ(editor.resolveScenePath("a.xml"), (std::filesystem::path(scenesDirectory()) / "a.xml").string());
        EXPECT_EQ(editor.resolveScenePath("dir/a.xml"), "dir/a.xml");
        EXPECT_EQ(editor.resolveScenePath(""), "");
    }

    TEST_F(EditorTest, CreateDuplicateAndDelete)
    {
        const ObjectID created = editor.createDefault(wos::ObjectCategory::PhysicalAsset);
        ASSERT_TRUE(created.isValid());
        const wos::PhysicalAsset* crate = editor.world().findAs<wos::PhysicalAsset>(created);
        ASSERT_NE(crate, nullptr);
        EXPECT_EQ(crate->name(), "Crate_01");
        EXPECT_TRUE(nearVector(crate->transform().position, osg::Vec3d(-2.0, 0.3, 0.0)));
        EXPECT_DOUBLE_EQ(crate->physics.mass, 20.0);
        EXPECT_EQ(editor.selected(), created);
        EXPECT_TRUE(editor.isDirty());

        // Второй объект той же категории — со следующим номером и дальше от начала.
        const ObjectID second = editor.createDefault(wos::ObjectCategory::PhysicalAsset);
        EXPECT_EQ(editor.world().find(second)->name(), "Crate_02");
        EXPECT_DOUBLE_EQ(editor.world().find(second)->transform().position.x, -3.5);

        // Копия — с суффиксом имени и на метр вперёд по X.
        editor.select(created);
        EXPECT_TRUE(editor.duplicateSelected());
        const wos::WorldObject* copy = editor.world().find(editor.selected());
        ASSERT_NE(copy, nullptr);
        EXPECT_EQ(copy->name(), "Crate_01_copy");
        EXPECT_DOUBLE_EQ(copy->transform().position.x, -1.0);
        EXPECT_EQ(editor.world().objectCount(), 4u);

        EXPECT_TRUE(editor.deleteSelected());
        EXPECT_EQ(editor.world().objectCount(), 3u);
        EXPECT_FALSE(editor.selected().isValid());
        EXPECT_TRUE(editor.world().find(created) != nullptr);
    }

    TEST_F(EditorTest, RenameAndResetTransform)
    {
        const ObjectID playerId = editor.playerCharacter();
        EXPECT_TRUE(editor.rename(playerId, "Hero"));
        EXPECT_EQ(editor.world().find(playerId)->name(), "Hero");
        EXPECT_FALSE(editor.rename(playerId, ""));
        EXPECT_EQ(editor.world().find(playerId)->name(), "Hero");
        EXPECT_FALSE(editor.rename(ObjectID::invalid(), "Nobody"));

        wos::Transform transform;
        transform.position = osg::Vec3d(3.0, 5.0, -2.0);
        transform.rotation = osg::Quatd(0.5, osg::Vec3d(0.0, 0.0, 1.0));
        transform.scale = osg::Vec3d(2.0, 2.0, 2.0);
        EXPECT_TRUE(editor.setTransform(playerId, transform));
        EXPECT_TRUE(editor.resetTransform(playerId));
        const wos::Transform& reset = editor.world().find(playerId)->transform();
        EXPECT_TRUE(nearVector(reset.position, osg::Vec3d(3.0, 0.0, -2.0)));
        EXPECT_TRUE(nearVector(reset.scale, osg::Vec3d(1.0, 1.0, 1.0)));
        EXPECT_DOUBLE_EQ(reset.rotation.w(), 1.0);
    }

    TEST_F(EditorTest, SetTransformRejectsInvalidValues)
    {
        const ObjectID playerId = editor.playerCharacter();
        wos::Transform transform;
        transform.position = osg::Vec3d(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0);
        EXPECT_FALSE(editor.setTransform(playerId, transform));
        transform.position = osg::Vec3d();
        transform.scale = osg::Vec3d(0.0, 1.0, 1.0);
        EXPECT_FALSE(editor.setTransform(playerId, transform));
        EXPECT_TRUE(nearVector(player()->transform().position, osg::Vec3d()));
        EXPECT_FALSE(editor.journal().empty());
    }

    TEST_F(EditorTest, EditingIsRefusedInSimulation)
    {
        EXPECT_TRUE(editor.perform(Action::Play));
        EXPECT_EQ(editor.mode(), wos::SceneMode::Simulation);
        EXPECT_FALSE(editor.canEdit());

        EXPECT_FALSE(editor.createDefault(wos::ObjectCategory::PhysicalAsset).isValid());
        EXPECT_FALSE(editor.duplicateSelected());
        EXPECT_FALSE(editor.deleteSelected());
        EXPECT_FALSE(editor.rename(editor.selected(), "Renamed"));

        wos::Transform transform;
        transform.position = osg::Vec3d(7.0, 0.0, 0.0);
        EXPECT_FALSE(editor.setTransform(editor.selected(), transform));
        EXPECT_TRUE(nearVector(player()->transform().position, osg::Vec3d()));
        EXPECT_EQ(editor.world().objectCount(), 1u);

        auto duplicated = editor.perform(Action::Duplicate);
        ASSERT_FALSE(duplicated);
        EXPECT_EQ(duplicated.error().code, wos::ErrorCode::WrongMode);
        for (const Action action : {Action::Save, Action::SaveAs, Action::NewScene, Action::Load})
        {
            auto refused = editor.perform(action);
            ASSERT_FALSE(refused) << static_cast<int>(action);
            EXPECT_EQ(refused.error().code, wos::ErrorCode::WrongMode);
        }

        // Инструмент в Simulation недоступен (клавиши 1–4 — виды камеры): ошибка режима, инструмент прежний.
        auto tool = editor.perform(Action::ToolMove);
        ASSERT_FALSE(tool);
        EXPECT_EQ(tool.error().code, wos::ErrorCode::WrongMode);
        EXPECT_EQ(editor.tool(), Tool::Select);
    }

    TEST_F(EditorTest, UnavailableReasonFollowsModeMatrix)
    {
        EXPECT_EQ(editor.unavailableReason(Action::Play), "");
        EXPECT_NE(editor.unavailableReason(Action::Pause), "");
        EXPECT_NE(editor.unavailableReason(Action::Resume), "");
        EXPECT_NE(editor.unavailableReason(Action::Stop), "");
        editor.clearSelection();
        EXPECT_NE(editor.unavailableReason(Action::Duplicate), "");       // объект не выбран
        EXPECT_NE(editor.unavailableReason(Action::FocusSelected), "");
        editor.select(editor.playerCharacter());
        EXPECT_EQ(editor.unavailableReason(Action::Duplicate), "");
        EXPECT_EQ(editor.unavailableReason(Action::FocusSelected), "");

        EXPECT_TRUE(editor.perform(Action::Play));
        EXPECT_EQ(editor.unavailableReason(Action::Pause), "");
        EXPECT_NE(editor.unavailableReason(Action::Play), "");
        EXPECT_NE(editor.unavailableReason(Action::Save), "");
        EXPECT_NE(editor.unavailableReason(Action::ToolSelect), "");
        EXPECT_NE(editor.unavailableReason(Action::Load), "");
        EXPECT_NE(editor.unavailableReason(Action::NewScene), "");

        EXPECT_TRUE(editor.perform(Action::Pause));
        EXPECT_EQ(editor.mode(), wos::SceneMode::Pause);
        EXPECT_EQ(editor.unavailableReason(Action::Resume), "");
        EXPECT_EQ(editor.unavailableReason(Action::Stop), "");
        EXPECT_EQ(editor.unavailableReason(Action::Save), "");
        EXPECT_EQ(editor.unavailableReason(Action::ToolMove), "");
        EXPECT_EQ(editor.unavailableReason(Action::NewScene), "");       // New Scene и Load в Pause разрешены
        EXPECT_NE(editor.unavailableReason(Action::Play), "");
    }

    TEST_F(EditorTest, PauseAllowsEditingAndStopRestoresBaseline)
    {
        EXPECT_TRUE(editor.perform(Action::Play));
        EXPECT_TRUE(editor.perform(Action::Pause));
        EXPECT_EQ(editor.modeText(), "Pause — мир заморожен");
        EXPECT_TRUE(editor.canEdit());

        wos::Transform transform;
        transform.position = osg::Vec3d(4.0, 0.0, 4.0);
        EXPECT_TRUE(editor.setTransform(editor.playerCharacter(), transform));
        EXPECT_TRUE(editor.isDirty());

        // Изменения не сохранены: Stop ждёт подтверждения, затем мир — к baseline.
        EXPECT_EQ(editor.requestStop(), Result::NeedsConfirmation);
        editor.confirm();
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
        EXPECT_FALSE(editor.isDirty());
        EXPECT_TRUE(nearVector(player()->transform().position, osg::Vec3d()));

        // Без изменений Stop сразу; правки в Pause после Play возвращаются.
        EXPECT_TRUE(editor.perform(Action::Play));
        EXPECT_TRUE(editor.perform(Action::Pause));
        transform.position = osg::Vec3d(1.0, 0.0, 1.0);
        EXPECT_TRUE(editor.setTransform(editor.playerCharacter(), transform));
        EXPECT_EQ(editor.requestResume(), Result::Done);
        EXPECT_EQ(editor.requestStop(), Result::NeedsConfirmation);
        EXPECT_TRUE(editor.perform(Action::Stop));                       // подтверждение — не ошибка
        EXPECT_EQ(editor.pendingConfirmation(), Confirmation::StopLosesChanges);
        EXPECT_EQ(editor.mode(), wos::SceneMode::Simulation);
        editor.confirm();
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
        EXPECT_TRUE(nearVector(player()->transform().position, osg::Vec3d()));
    }

    TEST_F(EditorTest, PlayWithUnsavedChangesAsksSaveOrCancel)
    {
        EXPECT_TRUE(editor.createDefault(wos::ObjectCategory::StaticAsset).isValid());
        EXPECT_TRUE(editor.isDirty());

        // Молчаливого сохранения нет: запуск ждёт решения, Cancel оставляет Edit.
        EXPECT_EQ(editor.requestPlay(), Result::NeedsConfirmation);
        EXPECT_EQ(editor.pendingConfirmation(), Confirmation::PlaySaveOrCancel);
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
        editor.cancelConfirmation();
        EXPECT_EQ(editor.pendingConfirmation(), Confirmation::None);
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);

        // Сохранять некуда: подтверждение открывает Save As; Play — после записи.
        TempSceneFile file("wos_editor_play_test.xml");
        EXPECT_EQ(editor.requestPlay(), Result::NeedsConfirmation);
        editor.confirm();
        EXPECT_EQ(editor.takeFileDialog(), FileDialog::SaveAs);
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
        EXPECT_TRUE(editor.saveSceneAs(file.path()));
        EXPECT_EQ(editor.mode(), wos::SceneMode::Simulation);
        EXPECT_FALSE(editor.isDirty());
        EXPECT_EQ(editor.world().scenePath(), file.path());

        EXPECT_TRUE(editor.perform(Action::Stop));
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
    }

    TEST_F(EditorTest, PlayWithUnsavedChangesSavesThenPlaysWhenPathKnown)
    {
        TempSceneFile file("wos_editor_play_saved_test.xml");
        ASSERT_TRUE(editor.saveSceneAs(file.path()));
        EXPECT_TRUE(editor.createDefault(wos::ObjectCategory::StaticAsset).isValid());
        EXPECT_EQ(editor.requestPlay(), Result::NeedsConfirmation);
        editor.confirm();
        EXPECT_EQ(editor.takeFileDialog(), FileDialog::None);
        EXPECT_EQ(editor.mode(), wos::SceneMode::Simulation);
        EXPECT_FALSE(editor.isDirty());
    }

    TEST_F(EditorTest, StopWithUnsavedChangesAsksConfirmation)
    {
        ASSERT_TRUE(loadSample());
        EXPECT_EQ(editor.requestStop(), Result::NotAllowed);             // Edit

        EXPECT_EQ(editor.requestPlay(), Result::Done);
        EXPECT_EQ(editor.requestPause(), Result::Done);
        wos::Transform transform;
        transform.position = osg::Vec3d(1.0, 0.0, 1.0);
        EXPECT_TRUE(editor.setTransform(ObjectID::of(3), transform));
        EXPECT_EQ(editor.requestStop(), Result::NeedsConfirmation);
        EXPECT_EQ(editor.pendingConfirmation(), Confirmation::StopLosesChanges);
        EXPECT_EQ(editor.mode(), wos::SceneMode::Pause);
        editor.cancelConfirmation();
        EXPECT_EQ(editor.mode(), wos::SceneMode::Pause);
        EXPECT_EQ(editor.requestStop(), Result::NeedsConfirmation);
        editor.confirm();
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
        EXPECT_TRUE(nearVector(editor.world().find(ObjectID::of(3))->transform().position,
                               osg::Vec3d(-2.0, 0.3, 0.0)));
        EXPECT_FALSE(editor.isDirty());
    }

    TEST_F(EditorTest, StopWithoutChangesIsImmediate)
    {
        ASSERT_TRUE(loadSample());
        EXPECT_EQ(editor.requestPlay(), Result::Done);
        EXPECT_EQ(editor.requestStop(), Result::Done);
        EXPECT_EQ(editor.mode(), wos::SceneMode::Edit);
    }

    TEST_F(EditorTest, LoadAndNewSceneWithUnsavedChangesAskConfirmation)
    {
        EXPECT_TRUE(editor.createDefault(wos::ObjectCategory::StaticAsset).isValid());

        EXPECT_EQ(editor.requestLoad(), Result::NeedsConfirmation);
        EXPECT_EQ(editor.pendingConfirmation(), Confirmation::LoadLosesChanges);
        EXPECT_EQ(editor.takeFileDialog(), FileDialog::None);
        editor.confirm();
        EXPECT_EQ(editor.takeFileDialog(), FileDialog::Load);
        EXPECT_EQ(editor.world().objectCount(), 2u);                     // сцена ещё не заменена

        EXPECT_EQ(editor.requestNewScene(), Result::NeedsConfirmation);
        EXPECT_EQ(editor.pendingConfirmation(), Confirmation::NewSceneLosesChanges);
        editor.cancelConfirmation();
        EXPECT_EQ(editor.world().objectCount(), 2u);
        EXPECT_EQ(editor.requestNewScene(), Result::NeedsConfirmation);
        editor.confirm();
        EXPECT_EQ(editor.world().objectCount(), 1u);
        EXPECT_FALSE(editor.isDirty());

        // Без изменений — сразу.
        EXPECT_EQ(editor.requestLoad(), Result::Done);
        EXPECT_EQ(editor.takeFileDialog(), FileDialog::Load);
        EXPECT_EQ(editor.requestNewScene(), Result::Done);
    }

    TEST_F(EditorTest, SaveResetsDirtyAndSetsBaseline)
    {
        TempSceneFile file("wos_editor_save_test.xml");
        EXPECT_FALSE(editor.saveScene());                                // пути ещё нет
        EXPECT_TRUE(editor.perform(Action::Save));                       // открывает Save As
        EXPECT_EQ(editor.takeFileDialog(), FileDialog::SaveAs);
        EXPECT_FALSE(editor.isDirty());

        EXPECT_TRUE(editor.createDefault(wos::ObjectCategory::PhysicalAsset).isValid());
        EXPECT_TRUE(editor.isDirty());
        ASSERT_TRUE(editor.saveSceneAs(file.path()));
        EXPECT_FALSE(editor.isDirty());
        EXPECT_EQ(editor.world().scenePath(), file.path());
        EXPECT_EQ(editor.sceneName(), "wos_editor_save_test.xml");

        // Файл читается обратно; объекты те же.
        auto loaded = wos::loadSceneFile(file.path());
        ASSERT_TRUE(loaded) << loaded.error().text();
        EXPECT_EQ(loaded->objects.size(), 2u);
        EXPECT_EQ(loaded->objects[1].name, "Crate_01");

        // Save в текущий путь — после новых правок.
        EXPECT_TRUE(editor.createDefault(wos::ObjectCategory::StaticAsset).isValid());
        EXPECT_TRUE(editor.isDirty());
        EXPECT_TRUE(editor.perform(Action::Save));
        EXPECT_FALSE(editor.isDirty());
        loaded = wos::loadSceneFile(file.path());
        ASSERT_TRUE(loaded);
        EXPECT_EQ(loaded->objects.size(), 3u);
    }

    TEST_F(EditorTest, SaveFailureKeepsDirtyAndPreviousFile)
    {
        TempSceneFile file("wos_editor_save_failure_test.xml");
        ASSERT_TRUE(editor.saveSceneAs(file.path()));
        EXPECT_TRUE(editor.createDefault(wos::ObjectCategory::StaticAsset).isValid());

        // Несуществующий каталог: запись не удалась, прежний путь и изменения действительны.
        const std::string badPath =
            (std::filesystem::path(scenesDirectory()) / "no_such_dir" / "scene.xml").string();
        EXPECT_FALSE(editor.saveSceneAs(badPath));
        EXPECT_NE(editor.message().find("Сцена не сохранена"), std::string::npos);
        EXPECT_EQ(editor.world().scenePath(), file.path());
        EXPECT_TRUE(editor.isDirty());
        EXPECT_TRUE(editor.world().find(editor.selected()) != nullptr);
    }

    TEST_F(EditorTest, SelectionAndFocusRequest)
    {
        EXPECT_FALSE(editor.select(ObjectID::invalid()));
        EXPECT_FALSE(editor.selected().isValid());
        EXPECT_FALSE(editor.perform(Action::FocusSelected));
        EXPECT_EQ(editor.takeFocusRequest(), ObjectID::invalid());
        EXPECT_TRUE(editor.select(editor.playerCharacter()));
        EXPECT_TRUE(editor.perform(Action::FocusSelected));
        EXPECT_EQ(editor.takeFocusRequest(), editor.playerCharacter());
        EXPECT_EQ(editor.takeFocusRequest(), ObjectID::invalid());
    }

    // --- Viewport: лучи, пересечения, gizmo --------------------------------------------------------

    TEST(ViewportMath, ScreenRayAndProjection)
    {
        using app::worlddraw::projectPoint;
        using app::worlddraw::screenRay;
        const ViewFrame view = cameraLookingAlongX(osg::Vec3d(-10.0, 0.0, 0.0));

        const app::worlddraw::Ray centerRay = screenRay(view, 800.0f, 450.0f);
        EXPECT_TRUE(nearVector(centerRay.origin, osg::Vec3d(-10.0, 0.0, 0.0)));
        EXPECT_TRUE(nearVector(centerRay.direction, osg::Vec3d(1.0, 0.0, 0.0)));

        // Правый верхний угол: вправо (+Z) и вверх (+Y).
        const app::worlddraw::Ray corner = screenRay(view, 1600.0f, 0.0f);
        EXPECT_GT(corner.direction.z(), 0.0);
        EXPECT_GT(corner.direction.y(), 0.0);

        float x = -1.0f, y = -1.0f;
        EXPECT_TRUE(projectPoint(view, osg::Vec3d(0.0, 0.0, 0.0), x, y));
        EXPECT_NEAR(x, 800.0f, 1e-3f);
        EXPECT_NEAR(y, 450.0f, 1e-3f);
        EXPECT_TRUE(projectPoint(view, osg::Vec3d(0.0, 10.0 * kTanHalfFovy, 0.0), x, y));
        EXPECT_NEAR(x, 800.0f, 1e-3f);
        EXPECT_NEAR(y, 0.0f, 1e-3f);
        EXPECT_FALSE(projectPoint(view, osg::Vec3d(-12.0, 0.0, 0.0), x, y));   // за камерой

        // Луч через центр проходит через точку центра кадра.
        const app::worlddraw::Ray through = screenRay(view, 800.0f, 450.0f);
        EXPECT_NEAR(through.direction * osg::Vec3d(0.0, 0.0, 0.0), 0.0, 1e-9);
        EXPECT_NEAR(app::worlddraw::pixelsPerUnit(view, osg::Vec3d(0.0, 0.0, 0.0)), kPixelsPerMeter, 1e-4);
        EXPECT_FLOAT_EQ(app::worlddraw::pixelsPerUnit(view, osg::Vec3d(-20.0, 0.0, 0.0)), 0.0f);
    }

    TEST(ViewportMath, RayIntersections)
    {
        using app::worlddraw::intersectBox;
        using app::worlddraw::intersectCapsule;
        using app::worlddraw::intersectSphere;

        app::worlddraw::Ray ray;
        ray.origin = osg::Vec3d();
        ray.direction = osg::Vec3d(1.0, 0.0, 0.0);

        std::optional<double> hit = intersectSphere(ray, osg::Vec3d(5.0, 0.0, 0.0), 1.0);
        ASSERT_TRUE(hit.has_value());
        EXPECT_NEAR(*hit, 4.0, 1e-9);
        EXPECT_FALSE(intersectSphere(ray, osg::Vec3d(5.0, 3.0, 0.0), 1.0).has_value());
        EXPECT_FALSE(intersectSphere(ray, osg::Vec3d(0.5, 0.0, 0.0), 1.0).has_value());    // изнутри
        EXPECT_FALSE(intersectSphere(ray, osg::Vec3d(-5.0, 0.0, 0.0), 1.0).has_value());   // сзади

        osg::Matrixd frame;
        frame.makeIdentity();
        frame.setTrans(osg::Vec3d(5.0, 0.0, 0.0));
        hit = intersectBox(ray, frame, osg::Vec3d(1.0, 1.0, 1.0));
        ASSERT_TRUE(hit.has_value());
        EXPECT_NEAR(*hit, 4.0, 1e-9);

        // Повёрнутая на 45° вокруг Y коробка: ближнее ребро на √2 ближе центра.
        frame.makeRotate(osg::Quatd(std::numbers::pi / 4.0, osg::Vec3d(0.0, 1.0, 0.0)));
        frame.setTrans(osg::Vec3d(5.0, 0.0, 0.0));
        hit = intersectBox(ray, frame, osg::Vec3d(1.0, 1.0, 1.0));
        ASSERT_TRUE(hit.has_value());
        EXPECT_NEAR(*hit, 5.0 - std::sqrt(2.0), 1e-9);

        // Коробка сбоку от луча — мимо; начало луча внутри — не попадание.
        frame.setTrans(osg::Vec3d(5.0, 2.0, 0.0));
        EXPECT_FALSE(intersectBox(ray, frame, osg::Vec3d(1.0, 1.0, 1.0)).has_value());
        osg::Matrixd aroundOrigin;
        aroundOrigin.makeIdentity();
        EXPECT_FALSE(intersectBox(ray, aroundOrigin, osg::Vec3d(1.0, 1.0, 1.0)).has_value());

        hit = intersectCapsule(ray, osg::Vec3d(5.0, 0.0, -1.0), osg::Vec3d(5.0, 0.0, 1.0), 0.5);
        ASSERT_TRUE(hit.has_value());
        EXPECT_NEAR(*hit, 4.5, 1e-9);
        EXPECT_FALSE(intersectCapsule(ray, osg::Vec3d(5.0, 0.0, -1.0), osg::Vec3d(5.0, 0.0, 1.0), 0.0).has_value());

        // Персонаж: капсула ростом 1,8 м с радиусом 0,3 в начале координат — в грудь.
        app::worlddraw::ProxyShape capsule;
        capsule.kind = app::worlddraw::ProxyShape::Kind::Capsule;
        capsule.frame.makeIdentity();
        capsule.frame.setTrans(osg::Vec3d(0.0, 0.9, 0.0));
        capsule.radius = 0.3;
        capsule.halfHeight = 0.6;
        ray.origin = osg::Vec3d(-5.0, 0.9, 0.0);
        hit = app::worlddraw::intersectProxy(ray, capsule);
        ASSERT_TRUE(hit.has_value());
        EXPECT_NEAR(*hit, 4.7, 1e-9);
    }

    TEST(ViewportMath, PickObjectReturnsNearest)
    {
        using app::worlddraw::objectProxies;
        using app::worlddraw::objectTop;
        using app::worlddraw::pickObject;

        wos::World world;
        wos::ObjectState nearBox = wos::makeObjectState(wos::ObjectCategory::PhysicalAsset, "Near", "assets/near");
        nearBox.physical.collision = wos::CollisionShape::box(osg::Vec3d(0.5, 0.5, 0.5));
        nearBox.transform.position = osg::Vec3d(3.0, 0.0, 0.0);
        wos::ObjectState farBox = wos::makeObjectState(wos::ObjectCategory::PhysicalAsset, "Far", "assets/far");
        farBox.physical.collision = wos::CollisionShape::box(osg::Vec3d(0.5, 0.5, 0.5));
        farBox.transform.position = osg::Vec3d(6.0, 0.0, 0.0);
        wos::ObjectState characterState = wos::makeObjectState(wos::ObjectCategory::Character, "NPC", "characters/npc");
        characterState.transform.position = osg::Vec3d(0.0, 0.0, 3.0);
        auto nearId = world.create(nearBox);
        auto farId = world.create(farBox);
        auto characterId = world.create(characterState);
        ASSERT_TRUE(nearId);
        ASSERT_TRUE(farId);
        ASSERT_TRUE(characterId);

        app::worlddraw::Ray ray;
        ray.origin = osg::Vec3d();
        ray.direction = osg::Vec3d(1.0, 0.0, 0.0);
        EXPECT_EQ(pickObject(ray, world), *nearId);
        ray.direction = osg::Vec3d(0.0, -1.0, 0.0);
        EXPECT_FALSE(pickObject(ray, world).isValid());
        ray.origin = osg::Vec3d(0.0, 0.9, 0.0);
        ray.direction = osg::Vec3d(0.0, 0.0, 1.0);
        EXPECT_EQ(pickObject(ray, world), *characterId);                  // капсула персонажа

        // Прокси: у ассета — его фигура в Transform объекта, у персонажа — капсула от точки стояния.
        std::vector<app::worlddraw::ProxyShape> proxies = objectProxies(*world.find(*nearId));
        ASSERT_EQ(proxies.size(), 1u);
        EXPECT_EQ(proxies[0].kind, app::worlddraw::ProxyShape::Kind::Box);
        EXPECT_TRUE(nearVector(proxies[0].frame.getTrans(), osg::Vec3d(3.0, 0.0, 0.0)));
        EXPECT_TRUE(nearVector(proxies[0].halfExtents, osg::Vec3d(0.5, 0.5, 0.5)));
        proxies = objectProxies(*world.find(*characterId));
        ASSERT_EQ(proxies.size(), 1u);
        EXPECT_EQ(proxies[0].kind, app::worlddraw::ProxyShape::Kind::Capsule);
        EXPECT_DOUBLE_EQ(proxies[0].frame.getTrans().y(), 0.9);
        EXPECT_DOUBLE_EQ(proxies[0].radius, app::worlddraw::kCharacterRadius);
        EXPECT_NEAR(objectTop(*world.find(*characterId)).y, app::worlddraw::kCharacterHeight, 1e-9);
    }

    TEST(ViewportMath, GizmoHandlesAndAxisMath)
    {
        using app::worlddraw::axisTranslation;
        using app::worlddraw::gizmoLength;
        using app::worlddraw::hitGizmoHandles;
        using app::worlddraw::hitGizmoRings;
        using app::worlddraw::projectPoint;
        using app::worlddraw::ringRotation;

        const osg::Vec3d origin(0.0, 0.0, 0.0);
        const ViewFrame view = cameraLookingAlongX(osg::Vec3d(-10.0, 0.0, 0.0));
        EXPECT_NEAR(gizmoLength(view, origin), kGizmoLength, 1e-6);   // pixelsPerUnit — float

        // Рукоять Y занимает 18 % высоты кадра вверх от центра; её конец — ось Y.
        float tipX = -1.0f, tipY = -1.0f;
        ASSERT_TRUE(projectPoint(view, origin + osg::Vec3d(0.0, kGizmoLength, 0.0), tipX, tipY));
        EXPECT_NEAR(450.0f - tipY, 0.18f * 900.0f, 1e-2f);
        EXPECT_EQ(hitGizmoHandles(view, origin, kGizmoLength, tipX, tipY, 10.0f).axis, GizmoAxis::Y);
        EXPECT_EQ(hitGizmoHandles(view, origin, kGizmoLength, 800.0f, 100.0f, 10.0f).axis, GizmoAxis::None);
        EXPECT_EQ(hitGizmoHandles(view, origin, kGizmoLength, 1100.0f, 450.0f, 10.0f).axis, GizmoAxis::None);
        EXPECT_EQ(hitGizmoHandles(view, osg::Vec3d(-20.0, 0.0, 0.0), kGizmoLength, 800.0f, 450.0f, 10.0f).axis,
                  GizmoAxis::None);                                       // за камерой

        // Смещение мыши вниз вдоль рукояти Y — минус метры (ось на экране направлена вверх).
        EXPECT_NEAR(axisTranslation(view, origin, GizmoAxis::Y, 0.0, 60.0), -60.0 / kPixelsPerMeter, 1e-6);
        EXPECT_NEAR(axisTranslation(view, origin, GizmoAxis::Z, 60.0, 0.0), 60.0 / kPixelsPerMeter, 1e-6);
        EXPECT_NEAR(axisTranslation(view, origin, GizmoAxis::X, 0.0, 60.0), 0.0, 1e-6);

        // Кольцо X (плоскость экрана): от «справа» к «вверху» — поворот против часовой — -90°.
        const double radius = 120.0;
        EXPECT_NEAR(ringRotation(view, origin, GizmoAxis::X, osg::Vec2d(800.0 + radius, 450.0),
                                 osg::Vec2d(800.0, 450.0 - radius)), -std::numbers::pi / 2.0, 1e-9);
        EXPECT_NEAR(ringRotation(view, origin, GizmoAxis::X, osg::Vec2d(800.0, 450.0),
                                 osg::Vec2d(900.0, 450.0)), 0.0, 1e-9);
        EXPECT_NEAR(ringRotation(view, origin, GizmoAxis::X, osg::Vec2d(800.0 + radius, 450.0),
                                 osg::Vec2d(800.0 - radius, 450.0)), std::numbers::pi, 1e-9);

        // Кольцо X видно с камеры как окружность радиуса рукояти: точка на ней — попадание.
        const float ringPixels = static_cast<float>(0.18 * 900.0);
        EXPECT_EQ(hitGizmoRings(view, origin, kGizmoLength, 800.0f + ringPixels, 450.0f, 6.0f).axis, GizmoAxis::X);
        EXPECT_EQ(hitGizmoRings(view, origin, kGizmoLength, 800.0f + ringPixels * 0.5f, 450.0f, 6.0f).axis,
                  GizmoAxis::Y);                                          // кольцо Y — горизонтальный диаметр
        EXPECT_EQ(hitGizmoRings(view, origin, kGizmoLength, 800.0f, 100.0f, 6.0f).axis, GizmoAxis::None);
    }

    TEST_F(EditorTest, GizmoDragMovesAlongChosenAxisOnly)
    {
        using app::worlddraw::projectPoint;
        const ViewFrame view = cameraLookingAlongX(osg::Vec3d(-10.0, 0.0, 0.0));
        const ObjectID playerId = editor.playerCharacter();

        // Перемещение: рукоять Y (вверх от центра), мышь вниз на 60 px — только Y.
        EXPECT_TRUE(editor.perform(Action::ToolMove));
        EXPECT_EQ(editor.tool(), Tool::Move);
        float tipX = -1.0f, tipY = -1.0f;
        ASSERT_TRUE(projectPoint(view, osg::Vec3d(0.0, kGizmoLength * 0.5, 0.0), tipX, tipY));
        editor.viewportPress(view, tipX, tipY);
        EXPECT_TRUE(editor.isDragging());
        EXPECT_EQ(editor.hoveredAxis(), GizmoAxis::Y);
        editor.viewportMove(view, tipX, tipY + 60.0f);
        EXPECT_TRUE(editor.isDragging());
        EXPECT_TRUE(nearVector(player()->transform().position, osg::Vec3d(0.0, -60.0 / kPixelsPerMeter, 0.0), 1e-6));
        editor.viewportRelease();
        EXPECT_FALSE(editor.isDragging());
        EXPECT_TRUE(editor.isDirty());

        // Щелчок мимо рукоятей — не перетаскивание, а выбор под курсором (мимо — снять выделение).
        editor.viewportPress(view, 800.0f, 30.0f);
        EXPECT_FALSE(editor.isDragging());
        editor.viewportRelease();
        EXPECT_FALSE(editor.selected().isValid());

        // Без выделения подсветки нет; в Simulation gizmo не действует, в Pause — снова.
        editor.viewportMove(view, tipX, tipY);
        EXPECT_EQ(editor.hoveredAxis(), GizmoAxis::None);
        TempSceneFile file("wos_editor_gizmo_test.xml");
        ASSERT_TRUE(editor.saveSceneAs(file.path()));                    // иначе Play ждёт подтверждения
        EXPECT_EQ(editor.requestPlay(), Result::Done);
        editor.select(playerId);
        editor.viewportPress(view, tipX, tipY);
        EXPECT_FALSE(editor.isDragging());
        editor.viewportMove(view, tipX, tipY);
        EXPECT_EQ(editor.hoveredAxis(), GizmoAxis::None);
        EXPECT_EQ(editor.requestPause(), Result::Done);
        editor.viewportMove(view, tipX, tipY);
        EXPECT_EQ(editor.hoveredAxis(), GizmoAxis::Y);
        editor.viewportPress(view, tipX, tipY);
        EXPECT_TRUE(editor.isDragging());
        editor.viewportRelease();
    }

    TEST_F(EditorTest, GizmoScaleAndRotate)
    {
        using app::worlddraw::projectPoint;
        const ViewFrame view = cameraLookingAlongX(osg::Vec3d(-10.0, 0.0, 0.0));
        const ObjectID playerId = editor.playerCharacter();
        float tipX = -1.0f, tipY = -1.0f;

        // Масштаб: рукоять Y, мышь вверх на 60 px — только компонент Y растёт
        // (смещение на длину рукояти — удвоение).
        EXPECT_TRUE(editor.perform(Action::ToolScale));
        ASSERT_TRUE(projectPoint(view, osg::Vec3d(0.0, kGizmoLength * 0.5, 0.0), tipX, tipY));
        editor.viewportPress(view, tipX, tipY);
        ASSERT_TRUE(editor.isDragging());
        editor.viewportMove(view, tipX, tipY - 60.0f);
        editor.viewportRelease();
        const osg::Vec3d& scale = player()->transform().scale;
        EXPECT_DOUBLE_EQ(scale.x, 1.0);
        EXPECT_DOUBLE_EQ(scale.z, 1.0);
        EXPECT_NEAR(scale.y, 1.0 + 60.0 / 162.0, 1e-6);

        // Поворот: кольцо X (плоскость экрана, ось — от камеры) на 45°, мышь к 135° —
        // кольцо следует за мышью против часовой стрелки: правое вращение на -90° вокруг X.
        EXPECT_TRUE(editor.perform(Action::ToolRotate));
        const double diagonal = 0.18 * 900.0 / std::sqrt(2.0);
        editor.viewportPress(view, static_cast<float>(800.0 + diagonal), static_cast<float>(450.0 - diagonal));
        ASSERT_TRUE(editor.isDragging()) << static_cast<int>(editor.hoveredAxis());
        EXPECT_EQ(editor.hoveredAxis(), GizmoAxis::X);
        editor.viewportMove(view, static_cast<float>(800.0 - diagonal), static_cast<float>(450.0 - diagonal));
        editor.viewportRelease();
        EXPECT_TRUE(test::sameRotation(player()->transform().rotation,
                                       osg::Quatd(-std::numbers::pi / 2.0, osg::Vec3d(1.0, 0.0, 0.0))));
    }

    TEST_F(EditorTest, ViewportPressSelectsObjectUnderCursor)
    {
        ASSERT_TRUE(loadSample());
        // Камера в 8 м перед ящиком, смотрит вдоль +Z (yaw 90°).
        ViewFrame view;
        view.pose = osg::matrixFromEuler(-2.0, 0.3, -8.0, 90.0, 0.0, 0.0);
        view.width = 1600.0f;
        view.height = 900.0f;

        editor.viewportPress(view, 800.0f, 450.0f);
        EXPECT_EQ(editor.selected(), ObjectID::of(3));                    // Crate
        editor.viewportPress(view, 1590.0f, 10.0f);
        EXPECT_FALSE(editor.selected().isValid());                        // мимо — выделение снято
    }

    // --- Панель (headless ImGui) ----------------------------------------------------------------

    class PanelFixture : public test::ImGuiHeadless
    {
    protected:
        void SetUp() override
        {
            ImGuiHeadless::SetUp();
            editor = std::make_unique<WorldEditor>(scenesDirectory());
            panel = std::make_unique<app::WorldPanel>(*editor);
        }

        void TearDown() override
        {
            // Панель ссылается на редактор — уничтожается раньше него.
            panel.reset();
            editor.reset();
            ImGuiHeadless::TearDown();
        }

        // Кадры приложения: ImGui::NewFrame → WorldPanel::draw → Render.
        void drawFrames(int count)
        {
            for (int index = 0; index < count; ++index)
            {
                ImGui::NewFrame();
                panel->draw();
                ImGui::Render();
            }
        }

        // Щелчок по точке экрана: наведение, нажатие, отпускание — каждый кадром.
        void click(const osg::Vec2d& point)
        {
            ImGuiIO& io = ImGui::GetIO();
            io.AddMousePosEvent(static_cast<float>(point[0]), static_cast<float>(point[1]));
            drawFrames(1);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            drawFrames(1);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            drawFrames(2);
        }

        std::optional<Row> treeRow(const char* name) const
        {
            for (const Row& row : panel->treeRowsForTests())
                if (row.name == name)
                    return row;
            return std::nullopt;
        }

        std::vector<std::string> treeNames() const
        {
            std::vector<std::string> names;
            for (const Row& row : panel->treeRowsForTests())
                names.push_back(row.name);
            return names;
        }

        std::optional<Row> button(const char* label) const
        {
            const Row* row = panel->buttonRowForTests(label);
            if (row == nullptr)
                return std::nullopt;
            return *row;
        }

        std::unique_ptr<WorldEditor> editor;
        std::unique_ptr<app::WorldPanel> panel;
    };

    TEST_F(PanelFixture, DrawsNewSceneWithPlayerRow)
    {
        drawFrames(3);
        EXPECT_GT(panel->topHeight(), 0.0f);
        EXPECT_EQ(treeNames(), std::vector<std::string>{"Player"});
        const std::optional<Row> row = treeRow("Player");
        ASSERT_TRUE(row.has_value());
        EXPECT_EQ(row->id, editor->playerCharacter());
        EXPECT_GT(row->maxX, row->minX);
        EXPECT_GT(row->maxY, row->minY);
        // Строка — в док-колонне у правого края и ниже меню с тулбаром.
        EXPECT_GT(row->minX, 800.0f);
        EXPECT_LT(row->maxX, 1600.0f);
        EXPECT_GT(row->minY, panel->topHeight());
        EXPECT_EQ(editor->mode(), wos::SceneMode::Edit);
    }

    TEST_F(PanelFixture, TreeShowsSampleSceneByGroups)
    {
        ASSERT_TRUE(editor->loadScene(sampleScenePath()));
        drawFrames(3);
        EXPECT_EQ(treeNames(), (std::vector<std::string>{"Player", "Crate", "Barrel", "Ground", "Hangar"}));
        EXPECT_EQ(editor->selected(), ObjectID::of(1));
    }

    TEST_F(PanelFixture, ClickTreeRowSelectsObject)
    {
        ASSERT_TRUE(editor->loadScene(sampleScenePath()));
        drawFrames(3);
        const std::optional<Row> hangar = treeRow("Hangar");
        ASSERT_TRUE(hangar.has_value());
        EXPECT_NE(editor->selected(), hangar->id);
        click(center(*hangar));
        EXPECT_EQ(editor->selected(), ObjectID::of(5));

        const std::optional<Row> crate = treeRow("Crate");
        ASSERT_TRUE(crate.has_value());
        click(center(*crate));
        EXPECT_EQ(editor->selected(), ObjectID::of(3));
        EXPECT_EQ(editor->mode(), wos::SceneMode::Edit);
    }

    TEST_F(PanelFixture, CreateButtonAddsObjectToTree)
    {
        drawFrames(3);
        const std::optional<Row> create = button("+ Physical");
        ASSERT_TRUE(create.has_value()) << "кнопка + Physical";
        click(center(*create));
        EXPECT_EQ(editor->counts().physical, 1u);
        EXPECT_TRUE(editor->isDirty());
        EXPECT_TRUE(editor->selected().isValid());
        drawFrames(2);
        const std::vector<std::string> names = treeNames();
        EXPECT_NE(std::find(names.begin(), names.end(), "Crate_01"), names.end());
    }

    TEST_F(PanelFixture, CreateButtonIsDisabledInSimulation)
    {
        EXPECT_EQ(editor->requestPlay(), Result::Done);
        drawFrames(3);
        const std::optional<Row> create = button("+ Physical");
        ASSERT_TRUE(create.has_value());
        click(center(*create));
        EXPECT_EQ(editor->counts().physical, 0u);
        EXPECT_EQ(editor->mode(), wos::SceneMode::Simulation);
    }

    TEST_F(PanelFixture, RenameModalFollowsObject)
    {
        drawFrames(3);
        const std::optional<Row> rename = button("Переименовать…");
        ASSERT_TRUE(rename.has_value());
        click(center(*rename));
        drawFrames(2);
        EXPECT_TRUE(panel->renameModalVisibleForTests());

        // Объект, которого больше нет, — окно закрывается само.
        EXPECT_TRUE(editor->deleteSelected());
        drawFrames(2);
        EXPECT_FALSE(panel->renameModalVisibleForTests());
    }

    TEST_F(PanelFixture, StopConfirmationModal)
    {
        ASSERT_TRUE(editor->loadScene(sampleScenePath()));
        EXPECT_EQ(editor->requestPlay(), Result::Done);
        EXPECT_EQ(editor->requestPause(), Result::Done);
        wos::Transform transform;
        transform.position = osg::Vec3d(1.0, 0.0, 1.0);
        EXPECT_TRUE(editor->setTransform(ObjectID::of(3), transform));
        EXPECT_EQ(editor->requestStop(), Result::NeedsConfirmation);
        drawFrames(2);
        EXPECT_TRUE(panel->confirmModalVisibleForTests());
        editor->cancelConfirmation();
        drawFrames(2);
        EXPECT_FALSE(panel->confirmModalVisibleForTests());
        EXPECT_EQ(editor->mode(), wos::SceneMode::Pause);
    }

    TEST_F(PanelFixture, FileDialogFromLoadAndSaveAs)
    {
        EXPECT_EQ(editor->requestLoad(), Result::Done);
        drawFrames(2);
        EXPECT_TRUE(panel->fileDialogVisibleForTests());
        EXPECT_EQ(editor->takeFileDialog(), FileDialog::None);            // панель забрала запрос

        // В Simulation файлы сцен недоступны: диалог закрывается.
        EXPECT_TRUE(editor->perform(Action::Play));
        drawFrames(2);
        EXPECT_FALSE(panel->fileDialogVisibleForTests());

        // Play при несохранённых изменениях: подтверждение → Save As → Play.
        EXPECT_TRUE(editor->perform(Action::Stop));
        EXPECT_TRUE(editor->createDefault(wos::ObjectCategory::StaticAsset).isValid());
        EXPECT_EQ(editor->requestPlay(), Result::NeedsConfirmation);
        drawFrames(2);
        EXPECT_TRUE(panel->confirmModalVisibleForTests());
        editor->confirm();
        drawFrames(2);
        EXPECT_FALSE(panel->confirmModalVisibleForTests());
        EXPECT_TRUE(panel->fileDialogVisibleForTests());
        EXPECT_EQ(editor->mode(), wos::SceneMode::Edit);
    }

    TEST_F(PanelFixture, DiagnosticsSectionDrawsAfterLoadFailure)
    {
        EXPECT_FALSE(editor->loadScene((std::filesystem::path(scenesDirectory()) / "missing.xml").string()));
        EXPECT_FALSE(editor->journal().empty());
        drawFrames(3);                                                     // журнал и сообщение — без ассертов
        EXPECT_EQ(treeNames(), std::vector<std::string>{"Player"});
    }
} // namespace
