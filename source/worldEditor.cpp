#include "worldEditor.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <utility>

#include <osg/Quatd>

#include "wos/ObjectFactory.h"
#include "wos/WorldObject.h"

namespace app
{
    namespace
    {
        constexpr size_t kJournalSize = 8;
        constexpr float kGizmoTolerancePx = 10.0f;
        constexpr double kMinimumScale = 0.05;

        std::string basename(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        std::string idText(wos::ObjectID id)
        {
            return std::to_string(id.value);
        }

        // Действия редактирования — только в Edit и Pause (GUI § 4).
        bool isEditOnly(WorldEditor::EditorAction action)
        {
            switch (action)
            {
            case WorldEditor::EditorAction::NewScene:
            case WorldEditor::EditorAction::Load:
            case WorldEditor::EditorAction::Save:
            case WorldEditor::EditorAction::SaveAs:
            case WorldEditor::EditorAction::Duplicate:
            case WorldEditor::EditorAction::Delete:
            case WorldEditor::EditorAction::ResetTransform:
            case WorldEditor::EditorAction::FocusSelected:
            case WorldEditor::EditorAction::ToolSelect:
            case WorldEditor::EditorAction::ToolMove:
            case WorldEditor::EditorAction::ToolRotate:
            case WorldEditor::EditorAction::ToolScale:
                return true;
            case WorldEditor::EditorAction::Play:
            case WorldEditor::EditorAction::Pause:
            case WorldEditor::EditorAction::Resume:
            case WorldEditor::EditorAction::Stop:
                break;
            }
            return false;
        }

        // Действия над выделенным объектом.
        bool needsSelection(WorldEditor::EditorAction action)
        {
            return action == WorldEditor::EditorAction::Duplicate || action == WorldEditor::EditorAction::Delete
                || action == WorldEditor::EditorAction::ResetTransform
                || action == WorldEditor::EditorAction::FocusSelected;
        }

        // Имя персонажа игрока и его ресурс.
        constexpr const char* kPlayerName = "Player";
        constexpr const char* kPlayerResource = "characters/player";

        wos::ObjectState playerState()
        {
            wos::ObjectState state = wos::makeObjectState(wos::ObjectCategory::Character, kPlayerName, kPlayerResource);
            state.character.controllerKind = wos::ControllerKind::Player;
            state.character.deathPolicy = wos::DeathPolicy::Remain;
            return state;
        }

        // Описание объекта категории по умолчанию: имя выдаётся редактором.
        wos::ObjectState defaultState(wos::ObjectCategory category, const std::string& name, size_t index)
        {
            wos::ObjectState state;
            switch (category)
            {
            case wos::ObjectCategory::Character:
                state = wos::makeObjectState(category, name, "characters/npc");
                break;
            case wos::ObjectCategory::PhysicalAsset:
                state = wos::makeObjectState(category, name, "assets/crate");
                state.physical.physics.mass = 20.0;
                state.physical.collision = wos::CollisionShape::box(osg::Vec3d(0.3, 0.3, 0.3));
                state.physical.durability.maxDurability = 50.0;
                state.physical.durability.currentDurability = 50.0;
                break;
            case wos::ObjectCategory::StaticAsset:
                state = wos::makeObjectState(category, name, "assets/static");
                state.staticAsset.collisions = {wos::CollisionShape::box(osg::Vec3d(0.5, 0.25, 0.5))};
                break;
            case wos::ObjectCategory::StructuralAsset:
                state = wos::makeObjectState(category, name, "assets/building");
                state.structural.collisions = {wos::CollisionShape::box(osg::Vec3d(3.0, 3.0, 3.0), osg::Vec3d(0.0, 3.0, 0.0))};
                break;
            }
            // Новый объект — на свободном месте перед началом координат, на полу.
            state.transform.position = osg::Vec3d(-2.0 - 1.5 * static_cast<double>(index), 0.0, 0.0);
            return state;
        }

        double defaultAboveFloor(wos::ObjectCategory category)
        {
            switch (category)
            {
            case wos::ObjectCategory::Character: return 0.0;
            case wos::ObjectCategory::PhysicalAsset: return 0.3;
            case wos::ObjectCategory::StaticAsset: return 0.25;
            case wos::ObjectCategory::StructuralAsset: return 0.0;
            }
            return 0.0;
        }
    }

    WorldEditor::WorldEditor(std::string sceneDirectory)
        : sceneDirectory_(std::move(sceneDirectory))
    {
        world_.setDiagnosticHandler([this](const wos::Error& error) { journalError(error); });
        newScene();
    }

    // --- Служебное --------------------------------------------------------------------------

    void WorldEditor::journalError(const wos::Error& error)
    {
        journal_.insert(journal_.begin(), error.text());
        if (journal_.size() > kJournalSize)
            journal_.resize(kJournalSize);
    }

    void WorldEditor::setMessage(std::string text)
    {
        message_ = std::move(text);
    }

    std::string WorldEditor::uniqueName(const std::string& base) const
    {
        std::vector<wos::WorldObject*> objects;
        world_.enumerate(objects);
        std::set<std::string> names;
        for (const wos::WorldObject* object : objects)
            names.insert(object->name());
        if (names.find(base) == names.end())
            return base;
        for (size_t index = 2;; ++index)
        {
            const std::string candidate = base + "_" + std::to_string(index);
            if (names.find(candidate) == names.end())
                return candidate;
        }
    }

    bool WorldEditor::ensurePlayer()
    {
        if (playerCharacter().isValid())
            return false;
        const ObjectID created = create(playerState());
        if (!created.isValid())
            return false;
        setMessage("Добавлен персонаж игрока: в сцене его не было");
        return true;
    }

    // --- Режимы -------------------------------------------------------------------------------

    std::string WorldEditor::modeText() const
    {
        switch (world_.mode())
        {
        case wos::SceneMode::Edit: return "Edit";
        case wos::SceneMode::Simulation: return "Simulation";
        case wos::SceneMode::Pause: return "Pause — мир заморожен";
        }
        return "Edit";
    }

    bool WorldEditor::playNow()
    {
        ensurePlayer();
        drag_.reset();
        auto played = world_.play();
        if (!played)
        {
            journalError(played.error());
            return false;
        }
        setMessage("Моделирование запущено");
        return true;
    }

    bool WorldEditor::stopNow()
    {
        drag_.reset();
        auto stopped = world_.stop();
        if (!stopped)
        {
            journalError(stopped.error());
            return false;
        }
        setMessage("Остановлено: сцена возвращена к последнему сохранённому состоянию");
        return true;
    }

    WorldEditor::CommandResult WorldEditor::requestPlay()
    {
        if (world_.mode() != wos::SceneMode::Edit)
            return CommandResult::NotAllowed;
        if (world_.isDirty())
        {
            // Save или Cancel — решение пользователя; молчаливого сохранения нет.
            pending_ = Confirmation::PlaySaveOrCancel;
            return CommandResult::NeedsConfirmation;
        }
        return playNow() ? CommandResult::Done : CommandResult::NotAllowed;
    }

    WorldEditor::CommandResult WorldEditor::requestPause()
    {
        if (world_.mode() != wos::SceneMode::Simulation)
            return CommandResult::NotAllowed;
        drag_.reset();
        auto paused = world_.pause();
        if (!paused)
        {
            journalError(paused.error());
            return CommandResult::NotAllowed;
        }
        setMessage("Пауза: мир заморожен, редактирование и сохранение разрешены");
        return CommandResult::Done;
    }

    WorldEditor::CommandResult WorldEditor::requestResume()
    {
        if (world_.mode() != wos::SceneMode::Pause)
            return CommandResult::NotAllowed;
        auto resumed = world_.resume();
        if (!resumed)
        {
            journalError(resumed.error());
            return CommandResult::NotAllowed;
        }
        setMessage("Моделирование продолжено");
        return CommandResult::Done;
    }

    WorldEditor::CommandResult WorldEditor::requestStop()
    {
        if (world_.mode() == wos::SceneMode::Edit)
            return CommandResult::NotAllowed;
        if (world_.isDirty())
        {
            // Stop не сохраняет несохранённые результаты (GUI § 4).
            pending_ = Confirmation::StopLosesChanges;
            return CommandResult::NeedsConfirmation;
        }
        return stopNow() ? CommandResult::Done : CommandResult::NotAllowed;
    }

    WorldEditor::CommandResult WorldEditor::requestNewScene()
    {
        if (world_.mode() == wos::SceneMode::Simulation)
            return CommandResult::NotAllowed;
        if (world_.isDirty())
        {
            pending_ = Confirmation::NewSceneLosesChanges;
            return CommandResult::NeedsConfirmation;
        }
        newScene();
        return CommandResult::Done;
    }

    WorldEditor::CommandResult WorldEditor::requestLoad()
    {
        if (world_.mode() == wos::SceneMode::Simulation)
            return CommandResult::NotAllowed;
        if (world_.isDirty())
        {
            // Загрузка другой сцены при несохранённых изменениях требует подтверждения.
            pending_ = Confirmation::LoadLosesChanges;
            return CommandResult::NeedsConfirmation;
        }
        dialog_ = FileDialog::Load;
        return CommandResult::Done;
    }

    void WorldEditor::confirm()
    {
        const Confirmation confirmation = pending_;
        pending_ = Confirmation::None;
        switch (confirmation)
        {
        case Confirmation::None:
            break;
        case Confirmation::StopLosesChanges:
            stopNow();
            break;
        case Confirmation::LoadLosesChanges:
            dialog_ = FileDialog::Load;
            break;
        case Confirmation::NewSceneLosesChanges:
            newScene();
            break;
        case Confirmation::PlaySaveOrCancel:
            if (world_.scenePath().empty())
            {
                // Сохранять некуда: сначала Save As, Play — после успешной записи.
                dialog_ = FileDialog::SaveAs;
                playAfterSave_ = true;
            }
            else if (saveScene())
            {
                playNow();
            }
            break;
        }
    }

    void WorldEditor::cancelConfirmation()
    {
        pending_ = Confirmation::None;
        playAfterSave_ = false;
    }

    WorldEditor::FileDialog WorldEditor::takeFileDialog()
    {
        const FileDialog dialog = dialog_;
        dialog_ = FileDialog::None;
        return dialog;
    }

    std::string WorldEditor::unavailableReason(EditorAction action) const
    {
        const wos::SceneMode mode = world_.mode();
        if (isEditOnly(action) && mode == wos::SceneMode::Simulation)
        {
            if (action == EditorAction::Save || action == EditorAction::SaveAs)
                return "В Simulation сохранение недоступно: перейдите в Pause";
            return "В Simulation редактирование запрещено: перейдите в Pause";
        }
        if (needsSelection(action) && !world_.find(selected_))
            return "Сначала выберите объект";
        switch (action)
        {
        case EditorAction::Play:
            if (mode != wos::SceneMode::Edit)
                return mode == wos::SceneMode::Pause ? "Play — только из Edit; здесь доступно Resume"
                                                     : "Моделирование уже идёт";
            break;
        case EditorAction::Pause:
            if (mode != wos::SceneMode::Simulation)
                return "Pause — только в Simulation";
            break;
        case EditorAction::Resume:
            if (mode != wos::SceneMode::Pause)
                return "Resume — только из Pause";
            break;
        case EditorAction::Stop:
            if (mode == wos::SceneMode::Edit)
                return "Stop — из Simulation или Pause";
            break;
        default:
            break;
        }
        return {};
    }

    std::expected<void, wos::Error> WorldEditor::perform(EditorAction action)
    {
        // Недоступное действие — ошибка с причиной: режим (WrongMode) или отсутствие
        // выделенного объекта (NotFound). Подтверждение — не ошибка.
        const std::string reason = unavailableReason(action);
        if (!reason.empty())
        {
            const wos::ErrorCode code = needsSelection(action) && world_.find(selected_) == nullptr
                                      ? wos::ErrorCode::NotFound : wos::ErrorCode::WrongMode;
            return std::unexpected(wos::Error(code, reason, selected_));
        }

        const auto command = [this](CommandResult result)
        {
            if (result == CommandResult::NotAllowed)
                return std::expected<void, wos::Error>(
                    std::unexpected(wos::Error(wos::ErrorCode::WrongMode, "Команда недоступна в режиме " + modeText())));
            return std::expected<void, wos::Error>({});
        };

        switch (action)
        {
        case EditorAction::NewScene: return command(requestNewScene());
        case EditorAction::Load: return command(requestLoad());
        case EditorAction::Play: return command(requestPlay());
        case EditorAction::Pause: return command(requestPause());
        case EditorAction::Resume: return command(requestResume());
        case EditorAction::Stop: return command(requestStop());
        case EditorAction::Save:
            if (world_.scenePath().empty())
            {
                dialog_ = FileDialog::SaveAs;           // пути ещё нет — Save As
                return {};
            }
            if (!saveScene())
            {
                // Запись не удалась: предложить другой путь (диалог показывает причину).
                dialog_ = FileDialog::SaveAs;
                return std::unexpected(world_.lastError());
            }
            return {};
        case EditorAction::SaveAs:
            dialog_ = FileDialog::SaveAs;
            return {};
        case EditorAction::Duplicate:
            return duplicateSelected() ? std::expected<void, wos::Error>({})
                                      : std::unexpected(wos::Error(wos::ErrorCode::NotFound, "Дублировать: объект не выбран", selected_));
        case EditorAction::Delete:
            return deleteSelected() ? std::expected<void, wos::Error>({})
                                   : std::unexpected(wos::Error(wos::ErrorCode::NotFound, "Удалить: объект не выбран", selected_));
        case EditorAction::ResetTransform:
            return resetTransform(selected_) ? std::expected<void, wos::Error>({})
                                            : std::unexpected(wos::Error(wos::ErrorCode::NotFound, "Сброс Transform: объект не выбран", selected_));
        case EditorAction::FocusSelected:
            focusRequest_ = selected_;
            return {};
        case EditorAction::ToolSelect: setTool(Tool::Select); return {};
        case EditorAction::ToolMove: setTool(Tool::Move); return {};
        case EditorAction::ToolRotate: setTool(Tool::Rotate); return {};
        case EditorAction::ToolScale: setTool(Tool::Scale); return {};
        }
        return std::unexpected(wos::Error(wos::ErrorCode::InvalidArgument, "Неизвестное действие"));
    }

    // --- Файлы сцен ----------------------------------------------------------------------------

    std::vector<std::string> WorldEditor::sceneFiles() const
    {
        std::vector<std::string> files;
        const std::filesystem::path directory = sceneDirectory_.empty() ? std::filesystem::path(".")
                                                                        : std::filesystem::path(sceneDirectory_);
        std::error_code code;
        if (std::filesystem::is_directory(directory, code))
        {
            for (const auto& entry : std::filesystem::directory_iterator(directory, code))
            {
                if (entry.is_regular_file(code) && entry.path().extension() == ".xml")
                    files.push_back(entry.path().string());
            }
        }
        std::sort(files.begin(), files.end());
        return files;
    }

    std::string WorldEditor::resolveScenePath(const std::string& text) const
    {
        if (text.empty() || text.find_first_of("/\\") != std::string::npos || sceneDirectory_.empty())
            return text;
        // Только имя файла — файл в каталоге сцен.
        return (std::filesystem::path(sceneDirectory_) / text).string();
    }

    std::string WorldEditor::sceneName() const
    {
        return world_.scenePath().empty() ? std::string("новая сцена") : basename(world_.scenePath());
    }

    void WorldEditor::newScene()
    {
        wos::SceneState state;
        wos::ObjectState player = playerState();
        player.id = ObjectID::of(1);
        state.objects.push_back(player);

        auto reset = world_.reset(state);
        if (!reset)
        {
            journalError(reset.error());
            return;
        }
        selected_ = player.id;
        drag_.reset();
        pending_ = Confirmation::None;
        playAfterSave_ = false;
        setMessage("Новая сцена");
    }

    bool WorldEditor::loadScene(const std::string& path)
    {
        drag_.reset();
        auto loaded = world_.load(path);
        if (!loaded)
        {
            // Текущая сцена не меняется (Engine_Logic § 3); причина — уже в журнале.
            setMessage("Сцена не загружена: " + basename(path));
            return false;
        }
        selected_ = playerCharacter();
        ensurePlayer();
        setMessage("Сцена загружена: " + basename(path) + " (" + std::to_string(world_.objectCount()) + " объектов)");
        return true;
    }

    bool WorldEditor::saveScene()
    {
        if (world_.scenePath().empty())
            return false;
        auto saved = world_.save(world_.scenePath());
        if (!saved)
        {
            setMessage("Сцена не сохранена: " + basename(world_.scenePath()));
            return false;
        }
        setMessage("Сцена сохранена: " + basename(world_.scenePath()));
        return true;
    }

    bool WorldEditor::saveSceneAs(const std::string& path)
    {
        auto saved = world_.save(path);
        if (!saved)
        {
            setMessage("Сцена не сохранена: " + basename(path));
            playAfterSave_ = false;
            return false;
        }
        setMessage("Сцена сохранена: " + basename(path));
        if (playAfterSave_)
        {
            playAfterSave_ = false;
            playNow();
        }
        return true;
    }

    // --- Объекты -----------------------------------------------------------------------------------

    bool WorldEditor::select(ObjectID id)
    {
        if (!world_.find(id))
        {
            selected_ = ObjectID::invalid();
            return false;
        }
        selected_ = id;
        return true;
    }

    wos::ObjectID WorldEditor::playerCharacter() const
    {
        std::vector<wos::Character*> characters;
        world_.enumerate(characters);
        for (const wos::Character* character : characters)
        {
            if (character->controller().kind() == wos::ControllerKind::Player)
                return character->id();
        }
        return ObjectID::invalid();
    }

    wos::ObjectID WorldEditor::create(const wos::ObjectState& state)
    {
        auto created = world_.create(state);
        if (!created)
        {
            journalError(created.error());
            return ObjectID::invalid();
        }
        selected_ = *created;
        return *created;
    }

    wos::ObjectID WorldEditor::createDefault(wos::ObjectCategory category)
    {
        std::vector<wos::WorldObject*> objects;
        world_.enumerate(objects);
        size_t index = 0;
        for (const wos::WorldObject* object : objects)
        {
            if (object->category() == category)
                ++index;
        }
        const char* base = category == wos::ObjectCategory::Character ? "Character"
                         : category == wos::ObjectCategory::PhysicalAsset ? "Crate"
                         : category == wos::ObjectCategory::StaticAsset ? "Static"
                                                                        : "Building";
        const std::string name = uniqueName(std::string(base) + "_" + (index < 9 ? "0" : "") + std::to_string(index + 1));

        // y = floor_height + aboveFloor; иначе берётся Transform описания.
        auto created = world_.create(defaultState(category, name, index), defaultAboveFloor(category));
        if (!created)
        {
            journalError(created.error());
            return ObjectID::invalid();
        }
        selected_ = *created;
        return *created;
    }

    bool WorldEditor::duplicateSelected()
    {
        const wos::WorldObject* source = world_.find(selected_);
        if (source == nullptr || !world_.canEdit())
            return false;

        wos::ObjectState copy = source->capture();
        copy.id = ObjectID::invalid();
        copy.name = uniqueName(source->name() + "_copy");
        // Копия — рядом с оригиналом: на метр вперёд по мировой оси X.
        copy.transform.position += osg::Vec3d(1.0, 0.0, 0.0);
        return create(copy).isValid();
    }

    bool WorldEditor::deleteSelected()
    {
        if (!world_.find(selected_) || !world_.canEdit())
            return false;
        const ObjectID id = selected_;
        auto destroyed = world_.destroy(id);
        if (!destroyed)
        {
            journalError(destroyed.error());
            return false;
        }
        selected_ = ObjectID::invalid();
        drag_.reset();
        return true;
    }

    bool WorldEditor::rename(ObjectID id, const std::string& name)
    {
        auto renamed = world_.rename(id, name);
        if (!renamed)
        {
            journalError(renamed.error());
            return false;
        }
        return true;
    }

    bool WorldEditor::resetTransform(ObjectID id)
    {
        const wos::WorldObject* object = world_.find(id);
        if (object == nullptr)
            return false;
        wos::Transform transform;
        transform.position = osg::Vec3d(object->transform().position.x, world_.floorHeight(), object->transform().position.z);
        return setTransform(id, transform);
    }

    bool WorldEditor::setTransform(ObjectID id, const wos::Transform& transform)
    {
        auto set = world_.setTransform(id, transform);
        if (!set)
        {
            journalError(set.error());
            return false;
        }
        return true;
    }

    bool WorldEditor::setObjectState(ObjectID id, const wos::ObjectState& state)
    {
        auto set = world_.setObjectState(id, state);
        if (!set)
        {
            journalError(set.error());
            return false;
        }
        return true;
    }

    wos::ObjectID WorldEditor::takeFocusRequest()
    {
        const ObjectID id = focusRequest_;
        focusRequest_ = ObjectID::invalid();
        return id;
    }

    // --- Инструменты и viewport ----------------------------------------------------------------------

    void WorldEditor::setTool(Tool tool)
    {
        if (!world_.canEdit())
            return;
        tool_ = tool;
        hovered_ = GizmoAxis::None;
    }

    void WorldEditor::viewportPress(const worlddraw::ViewFrame& view, float x, float y)
    {
        if (!world_.canEdit())
            return;

        // Рукоять gizmo выделенного объекта — начать перетаскивание.
        const wos::WorldObject* object = world_.find(selected_);
        if (tool_ != Tool::Select && object != nullptr)
        {
            const osg::Vec3d origin = object->transform().position;
            const double length = worlddraw::gizmoLength(view, origin);
            const worlddraw::GizmoHit hit = tool_ == Tool::Rotate
                ? worlddraw::hitGizmoRings(view, origin, length, x, y, kGizmoTolerancePx)
                : worlddraw::hitGizmoHandles(view, origin, length, x, y, kGizmoTolerancePx);
            if (hit.axis != GizmoAxis::None)
            {
                drag_ = Drag{hit.axis, selected_, object->transform(), osg::Vec2d(x, y)};
                hovered_ = hit.axis;
                return;
            }
        }

        // Иначе — выбор объекта под курсором; мимо — снять выделение.
        select(worlddraw::pickObject(worlddraw::screenRay(view, x, y), world_));
    }

    void WorldEditor::applyGizmo(const worlddraw::ViewFrame& view, float x, float y)
    {
        const wos::WorldObject* object = world_.find(drag_->id);
        if (object == nullptr)
        {
            drag_.reset();
            return;
        }

        const osg::Vec3d axis = worlddraw::gizmoAxisVector(drag_->axis);
        const osg::Vec3d& origin = drag_->start.position;
        const double dx = static_cast<double>(x) - drag_->startMouse.x;
        const double dy = static_cast<double>(y) - drag_->startMouse.y;
        wos::Transform transform = drag_->start;

        switch (tool_)
        {
        case Tool::Move:
            transform.position = origin + axis * worlddraw::axisTranslation(view, origin, drag_->axis, dx, dy);
            break;
        case Tool::Rotate:
        {
            // Правое вращение вокруг мировой оси после поворота объекта.
            const double angle = worlddraw::ringRotation(view, origin, drag_->axis, drag_->startMouse,
                                                         osg::Vec2d(x, y));
            transform.rotation = drag_->start.rotation * osg::Quatd(angle, axis);
            break;
        }
        case Tool::Scale:
        {
            // Смещение мыши на длину рукояти — удвоение масштаба вдоль оси.
            const double meters = worlddraw::axisScaleDelta(view, origin, drag_->axis, dx, dy);
            const double factor = 1.0 + meters / worlddraw::gizmoLength(view, origin);
            const int component = drag_->axis == GizmoAxis::X ? 0 : drag_->axis == GizmoAxis::Y ? 1 : 2;
            double components[3] = {drag_->start.scale.x, drag_->start.scale.y, drag_->start.scale.z};
            components[component] = std::max(kMinimumScale, drag_->start.scale[component] * factor);
            transform.scale = osg::Vec3d(components[0], components[1], components[2]);
            break;
        }
        case Tool::Select:
            break;
        }
        setTransform(drag_->id, transform);
    }

    void WorldEditor::viewportMove(const worlddraw::ViewFrame& view, float x, float y)
    {
        if (drag_.has_value())
        {
            applyGizmo(view, x, y);
            return;
        }

        // Подсветка рукояти под мышью.
        hovered_ = GizmoAxis::None;
        if (!world_.canEdit() || tool_ == Tool::Select)
            return;
        const wos::WorldObject* object = world_.find(selected_);
        if (object == nullptr)
            return;
        const osg::Vec3d origin = object->transform().position;
        const double length = worlddraw::gizmoLength(view, origin);
        const worlddraw::GizmoHit hit = tool_ == Tool::Rotate
            ? worlddraw::hitGizmoRings(view, origin, length, x, y, kGizmoTolerancePx)
            : worlddraw::hitGizmoHandles(view, origin, length, x, y, kGizmoTolerancePx);
        hovered_ = hit.axis;
    }

    void WorldEditor::viewportRelease()
    {
        drag_.reset();
    }

    // --- Статус ---------------------------------------------------------------------------------------

    WorldEditor::Counts WorldEditor::counts() const
    {
        Counts counts;
        std::vector<wos::WorldObject*> objects;
        world_.enumerate(objects);
        for (const wos::WorldObject* object : objects)
        {
            switch (object->category())
            {
            case wos::ObjectCategory::Character: ++counts.characters; break;
            case wos::ObjectCategory::PhysicalAsset: ++counts.physical; break;
            case wos::ObjectCategory::StaticAsset: ++counts.staticAssets; break;
            case wos::ObjectCategory::StructuralAsset: ++counts.structural; break;
            }
        }
        return counts;
    }

    std::string WorldEditor::statusLine() const
    {
        const Counts counts = this->counts();
        std::string text = modeText() + " · " + sceneName();
        if (world_.isDirty())
            text += "*";
        text += " · Characters " + std::to_string(counts.characters)
              + " · Physical " + std::to_string(counts.physical)
              + " · Static " + std::to_string(counts.staticAssets)
              + " · Structural " + std::to_string(counts.structural);
        return text;
    }
} // namespace app
