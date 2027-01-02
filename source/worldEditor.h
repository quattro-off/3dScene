#pragma once

// Редактор WOS (GUI v0.1): состояние редактора поверх wos::World — выделение,
// инструмент трансформации, команды режимов с подтверждениями, операции над
// объектами, файлы сцен и журнал диагностики. Без SDL, ImGui и OpenGL: приложение
// (scene3d_editor.cpp) и панель (worldPanel.h) вызывают его публичные методы,
// gui_tests проверяют логику с headless ImGui.
//
// Физику тел ассетов редактор не ведёт: тела описаны компонентами, физика
// подключается к World через wos::IPhysicsStep (привязка игрока — в приложении).

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include <osg/Vec2d>
#include <osg/Vec3d>

#include "wos/World.h"
#include "worldViewport.h"

namespace app
{
    class WorldEditor
    {
    public:
        using ObjectID = wos::ObjectID;
        using Tool = worlddraw::Tool;
        using GizmoAxis = worlddraw::GizmoAxis;

        // Подтверждение, которого ждёт команда (GUI § 4).
        enum class Confirmation
        {
            None,
            StopLosesChanges,        // Stop: несохранённые изменения после последнего Save будут потеряны
            LoadLosesChanges,        // Load другой сцены при несохранённых изменениях
            NewSceneLosesChanges,    // New Scene при несохранённых изменениях
            PlaySaveOrCancel         // Play при несохранённых изменениях: Save или Cancel
        };

        enum class CommandResult { Done, NotAllowed, NeedsConfirmation };

        // Диалог файла, который панель должна открыть (takeFileDialog()).
        enum class FileDialog { None, Load, SaveAs };

        // Действия редактора — меню, тулбар и горячие клавиши (GUI § 13).
        enum class EditorAction
        {
            NewScene, Load, Save, SaveAs,
            Play, Pause, Resume, Stop,
            Duplicate, Delete, ResetTransform, FocusSelected,
            ToolSelect, ToolMove, ToolRotate, ToolScale
        };

        // Счётчики объектов по категориям (GUI § 12).
        struct Counts
        {
            size_t characters = 0;
            size_t physical = 0;
            size_t staticAssets = 0;
            size_t structural = 0;
            size_t total() const { return characters + physical + staticAssets + structural; }
        };

        // sceneDirectory — каталог файлов сцен (scenes/ в каталоге данных приложения);
        // пуст — рабочий каталог.
        explicit WorldEditor(std::string sceneDirectory);

        WorldEditor(const WorldEditor&) = delete;
        WorldEditor& operator=(const WorldEditor&) = delete;

        wos::World& world() { return world_; }
        const wos::World& world() const { return world_; }
        const std::string& sceneDirectory() const { return sceneDirectory_; }

        // --- Режимы (GUI § 4, Engine_Logic § 1) ---------------------------------------

        wos::SceneMode mode() const { return world_.mode(); }
        bool canEdit() const { return world_.canEdit(); }
        bool isDirty() const { return world_.isDirty(); }

        // Команды режимов: при несохранённых изменениях требуют подтверждения,
        // молчаливого сохранения нет (Engine_Logic § 5, п. 3; GUI § 4).
        CommandResult requestPlay();
        CommandResult requestPause();
        CommandResult requestResume();
        CommandResult requestStop();
        CommandResult requestNewScene();
        CommandResult requestLoad();                // открывает диалог файла, если сцена не изменена

        Confirmation pendingConfirmation() const { return pending_; }

        // Ответ на подтверждение: выполнить то, что подтвердили (Stop / New Scene /
        // открыть диалог Load / Save перед Play). Для Play без сохранённого пути
        // открывается диалог Save As и Play выполняется после успешной записи.
        void confirm();
        void cancelConfirmation();

        // Диалог файла, запрошенный командой; после вызова сбрасывается.
        FileDialog takeFileDialog();

        // Выполняет действие (меню, тулбар, горячая клавиша). Ошибка — команда не
        // выполнена (WrongMode, не найден объект); подтверждение — не ошибка.
        std::expected<void, wos::Error> perform(EditorAction action);

        // --- Файлы сцен (GUI § 10) -----------------------------------------------------

        // *.xml каталога сцен, по алфавиту.
        std::vector<std::string> sceneFiles() const;

        // Путь по тексту поля диалога: имя без каталогов — в каталоге сцен.
        std::string resolveScenePath(const std::string& text) const;

        // Новая сцена: пустой мир с персонажем игрока (чистый, без имени файла).
        void newScene();

        // Load без подтверждения; false — файл не прочитан или некорректен, текущая
        // сцена не меняется (Engine_Logic § 3). Без персонажа игрока добавляет его.
        bool loadScene(const std::string& path);

        // Save в текущий путь; false — пути нет (открыть Save As) или запись не удалась.
        bool saveScene();

        // Save As; при успехе запускает Play, если его запросили до этого (confirm()).
        bool saveSceneAs(const std::string& path);

        // Имя файла сцены или «новая сцена».
        std::string sceneName() const;

        // --- Объекты (GUI § 6–§ 8) -----------------------------------------------------

        ObjectID selected() const { return selected_; }
        bool select(ObjectID id);
        void clearSelection() { selected_ = ObjectID::invalid(); }

        // Первый Character с PlayerController в порядке создания.
        ObjectID playerCharacter() const;

        // Создаёт объект по описанию (Edit/Pause); недействительный id — ошибка в журнале.
        ObjectID create(const wos::ObjectState& state);

        // Объект категории по умолчанию с уникальным именем рядом с началом координат.
        ObjectID createDefault(wos::ObjectCategory category);

        bool duplicateSelected();
        bool deleteSelected();
        bool rename(ObjectID id, const std::string& name);

        // Положение на полу (y = floor_height), тождественный поворот, масштаб 1.
        bool resetTransform(ObjectID id);
        bool setTransform(ObjectID id, const wos::Transform& transform);
        bool setObjectState(ObjectID id, const wos::ObjectState& state);

        // Фокус камеры на объекте: приложение забирает запрос (takeFocusRequest()).
        void requestFocus(ObjectID id) { focusRequest_ = id; }
        ObjectID takeFocusRequest();

        // --- Инструменты и viewport (GUI § 5) --------------------------------------------

        Tool tool() const { return tool_; }
        void setTool(Tool tool);

        // Ось рукояти под мышью (подсветка) и состояние перетаскивания.
        GizmoAxis hoveredAxis() const { return hovered_; }
        bool isDragging() const { return drag_.has_value(); }

        // Нажатие в viewport (Edit/Pause): рукоять gizmo выделенного объекта — начать
        // перетаскивание; иначе выбор объекта под курсором (мимо — снять выделение).
        void viewportPress(const worlddraw::ViewFrame& view, float x, float y);
        // Движение мыши: перетаскивание меняет Transform через setTransform; без
        // перетаскивания — подсветка рукояти.
        void viewportMove(const worlddraw::ViewFrame& view, float x, float y);
        void viewportRelease();

        // --- Статус (GUI § 12) -------------------------------------------------------------

        Counts counts() const;

        // Последние ошибки операций и подсистем, новые сверху.
        const std::vector<std::string>& journal() const { return journal_; }

        // Последнее сообщение о действии (загрузка, сохранение, запуск).
        const std::string& message() const { return message_; }

        // «Pause — мир заморожен», «Edit», «Simulation».
        std::string modeText() const;

        // Режим · сцена (*) · объекты по категориям.
        std::string statusLine() const;

        // Единственная строка подсказки, почему действие недоступно; пусто — доступно.
        std::string unavailableReason(EditorAction action) const;

    private:
        struct Drag
        {
            GizmoAxis axis = GizmoAxis::None;
            ObjectID id;
            wos::Transform start;
            osg::Vec2d startMouse;
        };

        void journalError(const wos::Error& error);
        void setMessage(std::string text);
        bool ensurePlayer();
        bool playNow();
        bool stopNow();
        std::string uniqueName(const std::string& base) const;
        void applyGizmo(const worlddraw::ViewFrame& view, float x, float y);

        wos::World world_;
        const std::string sceneDirectory_;
        ObjectID selected_ = ObjectID::invalid();
        Tool tool_ = Tool::Select;
        GizmoAxis hovered_ = GizmoAxis::None;
        std::optional<Drag> drag_;
        ObjectID focusRequest_ = ObjectID::invalid();
        Confirmation pending_ = Confirmation::None;
        bool playAfterSave_ = false;
        FileDialog dialog_ = FileDialog::None;
        std::vector<std::string> journal_;
        std::string message_;
    };
} // namespace app
