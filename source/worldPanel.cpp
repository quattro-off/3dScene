#include "worldPanel.h"

#include "imgui.h"
#include "panelLayout.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <osg/mathCompat.h>

#include "wos/WorldObject.h"

namespace app
{
    namespace
    {
        constexpr const char* kNoSelection =
            "Объект не выбран: выберите строку в иерархии или щёлкните по объекту в viewport.";
        constexpr const char* kSimulationBlocked =
            "В Simulation редактирование заблокировано — перейдите в Pause (Engine_Logic § 2).";

        const ImColor kModeEdit{0.60f, 0.70f, 0.90f, 1.0f};
        const ImColor kModeSimulation{0.0f, 158.0f / 255.0f, 47.0f / 255.0f, 1.0f};
        const ImColor kModePause{1.0f, 161.0f / 255.0f, 0.0f, 1.0f};
        const ImColor kErrorText{230.0f / 255.0f, 41.0f / 255.0f, 55.0f / 255.0f, 1.0f};
        const ImColor kAliveText{0.0f, 158.0f / 255.0f, 47.0f / 255.0f, 1.0f};
        const ImColor kDeadText{230.0f / 255.0f, 41.0f / 255.0f, 55.0f / 255.0f, 1.0f};
        const ImColor kToolActive{1.0f, 161.0f / 255.0f, 0.0f, 1.0f};

        const double kZero = 0.0;
        const double kOne = 1.0;
        const double kPositive = 0.001;         // нижняя граница величин, которые должны быть > 0
        const double kMinimumScale = 0.05;
        const double kMinimumSize = 0.001;

        std::string basename(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        void copyToBuffer(char* buffer, size_t size, const std::string& text)
        {
            std::snprintf(buffer, size, "%s", text.c_str());
        }

        const char* orDash(const std::string& text)
        {
            return text.empty() ? "—" : text.c_str();
        }

        // Скаляр: подпись слева, поле фиксированной ширины (panelLayout.h).
        bool dragDouble(const char* label, const char* id, double& value, double speed,
                        const double* minimum = nullptr, const double* maximum = nullptr, const char* format = "%.3f")
        {
            layout::LabelAndItemWidth(label, 0.5f, 140.0f);
            return ImGui::DragScalar(id, ImGuiDataType_Double, &value, speed, minimum, maximum, format);
        }

        bool dragDouble3(const char* label, const char* id, double* values, double speed,
                         const double* minimum = nullptr, const double* maximum = nullptr, const char* format = "%.3f")
        {
            layout::LabelAndItemWidth(label, 0.5f, 180.0f);
            return ImGui::DragScalarN(id, ImGuiDataType_Double, values, 3, speed, minimum, maximum, format);
        }

        // Поле текста со строкой объекта: правка применяется по Enter.
        bool editText(const char* label, char* buffer, size_t size, const std::string& text)
        {
            copyToBuffer(buffer, size, text);
            return ImGui::InputText(label, buffer, size, ImGuiInputTextFlags_EnterReturnsTrue);
        }

        void drawError(const std::string& text)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, static_cast<ImVec4>(kErrorText));
            ImGui::TextWrapped("%s", text.c_str());
            ImGui::PopStyleColor();
        }
    }

    WorldPanel::WorldPanel(WorldEditor& editor)
        : editor_(editor)
    {
    }

    // --- Элементы управления ------------------------------------------------------------------

    bool WorldPanel::actionButton(const char* label, WorldEditor::EditorAction action, const char* tooltip)
    {
        // Недоступное действие отключается с пояснением (GUI § 2.6).
        const std::string reason = editor_.unavailableReason(action);
        const bool enabled = reason.empty();
        ImGui::BeginDisabled(!enabled);
        const bool pressed = ImGui::Button(label);
        ImGui::EndDisabled();

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        {
            if (!enabled)
                ImGui::SetTooltip("%s", reason.c_str());
            else if (tooltip != nullptr)
                ImGui::SetTooltip("%s", tooltip);
        }

        if (pressed)
            static_cast<void>(editor_.perform(action));    // ошибки — в журнал редактора
        return pressed;
    }

    void WorldPanel::menuItem(const char* label, const char* shortcut, WorldEditor::EditorAction action)
    {
        const std::string reason = editor_.unavailableReason(action);
        if (ImGui::MenuItem(label, shortcut, false, reason.empty()))
        {
            static_cast<void>(editor_.perform(action));
        }
        else if (!reason.empty()
                 && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip("%s", reason.c_str());
        }
    }

    bool WorldPanel::toolButton(const char* label, const char* shortcut, WorldEditor::Tool tool)
    {
        const bool active = editor_.tool() == tool;
        if (active)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, static_cast<ImVec4>(kToolActive));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.10f, 0.10f, 0.12f, 1.0f));
        }
        const WorldEditor::EditorAction action = tool == WorldEditor::Tool::Select ? WorldEditor::EditorAction::ToolSelect
                                      : tool == WorldEditor::Tool::Move ? WorldEditor::EditorAction::ToolMove
                                      : tool == WorldEditor::Tool::Rotate ? WorldEditor::EditorAction::ToolRotate
                                                                           : WorldEditor::EditorAction::ToolScale;
        const bool pressed = actionButton(label, action, shortcut);
        if (active)
            ImGui::PopStyleColor(2);
        return pressed;
    }

    bool WorldPanel::createButton(const char* label)
    {
        const bool pressed = ImGui::Button(label);
#if defined(SCENE3D_GUI_TESTS)
        const ImVec2 minimum = ImGui::GetItemRectMin();
        const ImVec2 maximum = ImGui::GetItemRectMax();
        buttons_.push_back(TreeRow{label, wos::ObjectID::invalid(), minimum.x, minimum.y, maximum.x, maximum.y});
#endif
        return pressed;
    }

#if defined(SCENE3D_GUI_TESTS)
    const WorldPanel::TreeRow* WorldPanel::buttonRowForTests(const char* label) const
    {
        for (const TreeRow& row : buttons_)
            if (row.name == label)
                return &row;
        return nullptr;
    }
#endif

    // --- Меню и панель режимов -----------------------------------------------------------------

    void WorldPanel::drawMainMenu()
    {
        if (!ImGui::BeginMainMenuBar())
            return;

        if (ImGui::BeginMenu("3dScene"))
        {
            ImGui::TextDisabled("Редактор WOS — World Object System 0.1");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("File"))
        {
            menuItem("Новая сцена", nullptr, WorldEditor::EditorAction::NewScene);
            menuItem("Загрузить сцену…", "Ctrl+O", WorldEditor::EditorAction::Load);
            ImGui::Separator();
            menuItem("Сохранить", "Ctrl+S", WorldEditor::EditorAction::Save);
            menuItem("Сохранить как…", "Ctrl+Shift+S", WorldEditor::EditorAction::SaveAs);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit"))
        {
            menuItem("Дублировать", "Ctrl+D", WorldEditor::EditorAction::Duplicate);
            menuItem("Удалить", "Delete", WorldEditor::EditorAction::Delete);
            menuItem("Сбросить Transform", nullptr, WorldEditor::EditorAction::ResetTransform);
            ImGui::Separator();
            menuItem("Выбор", "1", WorldEditor::EditorAction::ToolSelect);
            menuItem("Перемещение", "2", WorldEditor::EditorAction::ToolMove);
            menuItem("Поворот", "3", WorldEditor::EditorAction::ToolRotate);
            menuItem("Масштаб", "4", WorldEditor::EditorAction::ToolScale);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View"))
        {
            menuItem("Фокус на выделенном", nullptr, WorldEditor::EditorAction::FocusSelected);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Scene"))
        {
            // Space — Play/Pause/Resume по режиму; Stop клавишей не вызывается (GUI § 13).
            menuItem("Play", "Space", WorldEditor::EditorAction::Play);
            menuItem("Pause", "Space", WorldEditor::EditorAction::Pause);
            menuItem("Resume", "Space", WorldEditor::EditorAction::Resume);
            menuItem("Stop", nullptr, WorldEditor::EditorAction::Stop);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    void WorldPanel::drawToolbar()
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImGuiStyle& style = ImGui::GetStyle();
        const float height = ImGui::GetFrameHeight() + 2.0f * style.FramePadding.y + 2.0f * style.WindowPadding.y;

        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, height));
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize
                                     | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
                                     | ImGuiWindowFlags_NoSavedSettings;
        if (!ImGui::Begin("##wosToolbar", nullptr, flags))
        {
            ImGui::End();
            topHeight_ = viewport->WorkPos.y + height;
            return;
        }

        // Режим: цветной индикатор и текст; в Pause видно, что мир заморожен (GUI § 4).
        const wos::SceneMode mode = editor_.mode();
        const ImColor& color = mode == wos::SceneMode::Edit ? kModeEdit
                             : mode == wos::SceneMode::Simulation ? kModeSimulation : kModePause;
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float radius = ImGui::GetFontSize() * 0.35f;
        ImGui::GetWindowDrawList()->AddCircleFilled(
            ImVec2(cursor.x + radius + 2.0f, cursor.y + ImGui::GetFrameHeight() * 0.5f), radius, color);
        ImGui::AlignTextToFramePadding();
        ImGui::Indent(2.0f * radius + 6.0f);
        ImGui::Text("%s", editor_.modeText().c_str());
        ImGui::Unindent(2.0f * radius + 6.0f);

        // Доступность команд — по матрице режимов (GUI § 4).
        ImGui::SameLine();
        actionButton("Play", WorldEditor::EditorAction::Play, "Space");
        ImGui::SameLine();
        actionButton("Pause", WorldEditor::EditorAction::Pause, "Space");
        ImGui::SameLine();
        actionButton("Resume", WorldEditor::EditorAction::Resume, "Space");
        ImGui::SameLine();
        actionButton("Stop", WorldEditor::EditorAction::Stop);
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Сцена: имя файла и признак несохранённых изменений.
        const std::string scene = editor_.sceneName() + (editor_.isDirty() ? " *" : "");
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Сцена: %s", scene.c_str());
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        {
            const std::string& path = editor_.world().scenePath();
            ImGui::SetTooltip("%s", path.empty() ? "Сцена ещё не сохранена" : path.c_str());
        }
        ImGui::SameLine();
        actionButton("Save", WorldEditor::EditorAction::Save, "Ctrl+S");
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        toolButton("Выбор (1)", nullptr, WorldEditor::Tool::Select);
        ImGui::SameLine();
        toolButton("Перемещение (2)", nullptr, WorldEditor::Tool::Move);
        ImGui::SameLine();
        toolButton("Поворот (3)", nullptr, WorldEditor::Tool::Rotate);
        ImGui::SameLine();
        toolButton("Масштаб (4)", nullptr, WorldEditor::Tool::Scale);

        topHeight_ = ImGui::GetWindowHeight() + viewport->WorkPos.y;
        ImGui::End();
    }

    // --- Док-колонка ----------------------------------------------------------------------------

    void WorldPanel::drawDock()
    {
        const ImGuiIO& io = ImGui::GetIO();
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float scale = io.DisplayFramebufferScale.x;
        const float defaultWidth = 440.0f * scale;
        const float minWidth = std::min(360.0f * scale, viewport->WorkSize.x * 0.6f);
        const float width = panelWidth_ > 0.0f ? panelWidth_ : defaultWidth;

        // Колонна прижата к правому краю и тянется от тулбара до низа окна; ширина
        // меняется пользователем от левого края (высота фиксирована).
        const float top = viewport->WorkPos.y + topHeight_;
        const float height = viewport->WorkPos.y + viewport->WorkSize.y - top;
        ImGui::SetNextWindowSizeConstraints(ImVec2(minWidth, height), ImVec2(FLT_MAX, height));
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - width, top), ImGuiCond_Always);

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse;
        if (!ImGui::Begin("World##wosDock", nullptr, flags))
        {
            ImGui::End();
            return;
        }

        // Вкладки подсистем — в одной док-колонке (GUI § 2.2, § 9.3); пока только World.
        if (ImGui::BeginTabBar("##wosTabs", ImGuiTabBarFlags_FittingPolicyResizeDown))
        {
            if (ImGui::BeginTabItem("World"))
            {
                if (ImGui::CollapsingHeader("Иерархия объектов", ImGuiTreeNodeFlags_DefaultOpen))
                    drawHierarchy();
                if (ImGui::CollapsingHeader("Свойства объекта", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    const wos::WorldObject* object = editor_.world().find(editor_.selected());
                    if (object == nullptr)
                        layout::TextWrappedDisabled(kNoSelection);
                    else
                        drawProperties(*object);
                }
                if (ImGui::CollapsingHeader("Статус и диагностика", ImGuiTreeNodeFlags_DefaultOpen))
                    drawStatus();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        drawFileDialog();
        drawRenameModal();
        drawConfirmModal();

        panelWidth_ = ImGui::GetWindowWidth();
        ImGui::End();
    }

    void WorldPanel::draw()
    {
        drawMainMenu();
        drawToolbar();
        drawDock();
    }

    // --- Иерархия объектов (GUI § 6) -------------------------------------------------------------

    void WorldPanel::drawObjectRow(const wos::WorldObject& object)
    {
        const bool selected = object.id() == editor_.selected();

        // Идентификатор строки — ObjectID: имена экземпляров могут повторяться.
        const std::string label = object.name() + "##" + std::to_string(object.id().value);
        if (ImGui::Selectable(label.c_str(), selected))
            editor_.select(object.id());

        // ObjectID — в подсказке (GUI § 6).
        ImGui::SetItemTooltip("%s · ObjectID %llu", object.typeName(),
                              static_cast<unsigned long long>(object.id().value));
#if defined(SCENE3D_GUI_TESTS)
        const ImVec2 minimum = ImGui::GetItemRectMin();
        const ImVec2 maximum = ImGui::GetItemRectMax();
        treeRows_.push_back(TreeRow{object.name(), object.id(), minimum.x, minimum.y, maximum.x, maximum.y});
#endif
        if (object.category() == wos::ObjectCategory::Character
            && !static_cast<const wos::Character&>(object).isAlive())
        {
            // Состояние персонажа — у правого края строки.
            const float textWidth = ImGui::CalcTextSize("Dead").x;
            const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            ImGui::SameLine(right - textWidth - 12.0f);
            ImGui::TextColored(static_cast<ImVec4>(kDeadText), "Dead");
        }
    }

    void WorldPanel::drawHierarchy()
    {
#if defined(SCENE3D_GUI_TESTS)
        treeRows_.clear();
        buttons_.clear();
#endif
        const wos::World& world = editor_.world();
        std::vector<wos::Character*> characters;
        std::vector<wos::PhysicalAsset*> physical;
        std::vector<wos::StaticAsset*> statics;
        std::vector<wos::StructuralAsset*> structurals;
        world.enumerate(characters);
        world.enumerate(physical);
        world.enumerate(statics);
        world.enumerate(structurals);

        constexpr ImGuiTreeNodeFlags kGroup = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (ImGui::TreeNodeEx("##characters", kGroup, "Characters (%zu)", characters.size()))
        {
            for (const wos::Character* character : characters)
                drawObjectRow(*character);
            ImGui::TreePop();
        }
        if (ImGui::TreeNodeEx("##assets", kGroup, "Assets (%zu)",
                              physical.size() + statics.size() + structurals.size()))
        {
            if (ImGui::TreeNodeEx("##physical", kGroup, "Physical Assets (%zu)", physical.size()))
            {
                for (const wos::PhysicalAsset* asset : physical)
                    drawObjectRow(*asset);
                ImGui::TreePop();
            }
            if (ImGui::TreeNodeEx("##static", kGroup, "Static Assets (%zu)", statics.size()))
            {
                for (const wos::StaticAsset* asset : statics)
                    drawObjectRow(*asset);
                ImGui::TreePop();
            }
            if (ImGui::TreeNodeEx("##structural", kGroup, "Structural Assets (%zu)", structurals.size()))
            {
                // StructuralAsset — одной строкой как единый объект (GUI § 6).
                for (const wos::StructuralAsset* asset : structurals)
                    drawObjectRow(*asset);
                ImGui::TreePop();
            }
            ImGui::TreePop();
        }

        // Создание объектов (GUI § 7): только в Edit и Pause.
        const bool editable = editor_.canEdit();
        ImGui::BeginDisabled(!editable);
        if (createButton("+ Character"))
            static_cast<void>(editor_.createDefault(wos::ObjectCategory::Character));
        layout::SameLineIfFits("+ Physical");
        if (createButton("+ Physical"))
            static_cast<void>(editor_.createDefault(wos::ObjectCategory::PhysicalAsset));
        layout::SameLineIfFits("+ Static");
        if (createButton("+ Static"))
            static_cast<void>(editor_.createDefault(wos::ObjectCategory::StaticAsset));
        layout::SameLineIfFits("+ Structural");
        if (createButton("+ Structural"))
            static_cast<void>(editor_.createDefault(wos::ObjectCategory::StructuralAsset));
        ImGui::EndDisabled();
        if (!editable)
            layout::TextWrappedDisabled(kSimulationBlocked);

        // Действия над выделенным объектом.
        actionButton("Дублировать  Ctrl+D", WorldEditor::EditorAction::Duplicate);
        layout::SameLineIfFits("Удалить  Del");
        actionButton("Удалить  Del", WorldEditor::EditorAction::Delete);
        layout::SameLineIfFits("Переименовать…");
        {
            const std::string reason = editor_.unavailableReason(WorldEditor::EditorAction::ResetTransform);
            ImGui::BeginDisabled(!reason.empty());
            if (createButton("Переименовать…"))
            {
                renameTarget_ = editor_.selected();
                const wos::WorldObject* object = editor_.world().find(renameTarget_);
                copyToBuffer(renameText_, sizeof(renameText_), object != nullptr ? object->name() : "");
                // OpenPopup — в drawRenameModal(): идентификатор окна считается по стеку ID,
                // а здесь он включает вкладку, у BeginPopupModal — нет.
                renameRequested_ = true;
            }
            ImGui::EndDisabled();
            if (!reason.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", reason.c_str());
        }
        actionButton("Сброс Transform", WorldEditor::EditorAction::ResetTransform);
        layout::SameLineIfFits("Фокус");
        actionButton("Фокус", WorldEditor::EditorAction::FocusSelected, "Свободная камера подъезжает к объекту");
    }

    // --- Свойства объекта (GUI § 8) --------------------------------------------------------------

    void WorldPanel::drawProperties(const wos::WorldObject& object)
    {
        ImGui::SeparatorText("Общие");
        drawCommonFields(object);
        ImGui::SeparatorText("Transform");
        drawTransform(object);
        ImGui::SeparatorText("Компоненты");
        switch (object.category())
        {
        case wos::ObjectCategory::Character:
            drawCharacterFields(static_cast<const wos::Character&>(object));
            break;
        case wos::ObjectCategory::PhysicalAsset:
            drawPhysicalFields(static_cast<const wos::PhysicalAsset&>(object));
            break;
        case wos::ObjectCategory::StaticAsset:
            drawStaticFields(static_cast<const wos::StaticAsset&>(object));
            break;
        case wos::ObjectCategory::StructuralAsset:
            drawStructuralFields(static_cast<const wos::StructuralAsset&>(object));
            break;
        }
    }

    void WorldPanel::drawCommonFields(const wos::WorldObject& object)
    {
        const bool editable = editor_.canEdit();

        // Name; ObjectID (read-only); Category/Type; Resource reference (GUI § 8.1).
        char name[128];
        ImGui::BeginDisabled(!editable);
        if (editText("Имя", name, sizeof(name), object.name()))
            editor_.rename(object.id(), name);
        ImGui::EndDisabled();

        ImGui::AlignTextToFramePadding();
        ImGui::Text("ObjectID: %llu", static_cast<unsigned long long>(object.id().value));
        ImGui::SameLine();
        ImGui::TextDisabled("%s", object.typeName());
        if (object.isPendingRemoval())
            ImGui::TextColored(static_cast<ImVec4>(kDeadText), "В очереди на удаление");

        char resource[512];
        ImGui::BeginDisabled(!editable);
        if (editText("Ресурс", resource, sizeof(resource), object.resource()))
        {
            wos::ObjectState state = object.capture();
            state.resource = resource;
            editor_.setObjectState(object.id(), state);
        }
        ImGui::EndDisabled();
    }

    void WorldPanel::drawTransform(const wos::WorldObject& object)
    {
        const bool editable = editor_.canEdit();
        const wos::Transform& transform = object.transform();

        // Углы Эйлера (градусы, поза проекта) непрерывны относительно прошлого кадра —
        // без скачков на ±180° при перетаскивании поля.
        osg::Vec3d euler;
        if (eulerId_ == object.id())
            euler = osg::eulerDegFromMatrixPrev(transform.matrix(), lastEuler_);
        else
            euler = osg::eulerFromMatrix(transform.matrix());
        lastEuler_ = euler;
        eulerId_ = object.id();

        double position[3] = {transform.position.x, transform.position.y, transform.position.z};
        double angles[3] = {euler.x, euler.y, euler.z};
        double scale[3] = {transform.scale.x, transform.scale.y, transform.scale.z};

        wos::Transform next = transform;
        bool changed = false;
        ImGui::BeginDisabled(!editable);
        if (dragDouble3("Позиция, м", "##position", position, 0.01))
        {
            next.position = osg::Vec3d(position[0], position[1], position[2]);
            changed = true;
        }
        if (dragDouble3("Поворот, °", "##rotation", angles, 0.5, nullptr, nullptr, "%.1f"))
        {
            next.rotation = osg::quatFromMatrix(osg::matrixFromEuler(0.0, 0.0, 0.0, angles[0], angles[1], angles[2]));
            changed = true;
        }
        // Масштаб проверяется на допустимость: каждый компонент > 0 (GUI § 5).
        if (dragDouble3("Масштаб", "##scale", scale, 0.01, &kMinimumScale))
        {
            next.scale = osg::Vec3d(scale[0], scale[1], scale[2]);
            changed = true;
        }
        ImGui::EndDisabled();
        if (!editable)
            layout::TextWrappedDisabled(kSimulationBlocked);
        if (changed)
            editor_.setTransform(object.id(), next);
    }

    void WorldPanel::drawCharacterFields(const wos::Character& character)
    {
        const bool editable = editor_.canEdit();
        wos::ObjectState state = character.capture();
        wos::CharacterState& next = state.character;
        bool changed = false;

        // Способ управления задаётся отдельно от типа и меняется без пересоздания:
        // только реально доступные реализации (GUI § 7.1; Classes § 5.1).
        std::vector<wos::ControllerKind> kinds = wos::World::availableControllers();
        if (std::find(kinds.begin(), kinds.end(), next.controllerKind) == kinds.end())
            kinds.insert(kinds.begin(), next.controllerKind);       // None/AI из файла — показать текущий
        ImGui::BeginDisabled(!editable);
        if (ImGui::BeginCombo("Управление", wos::toString(next.controllerKind)))
        {
            for (const wos::ControllerKind kind : kinds)
            {
                const bool current = kind == next.controllerKind;
                if (ImGui::Selectable(wos::toString(kind), current) && !current)
                {
                    next.controllerKind = kind;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();

        // Alive/Dead и здоровье (GUI § 8.2, § 11): в Simulation read-only.
        const bool alive = character.isAlive();
        ImGui::TextColored(static_cast<ImVec4>(alive ? kAliveText : kDeadText), "%s", alive ? "Alive" : "Dead");
        ImGui::BeginDisabled(!editable);
        double maxHealth = next.maxHealth;
        if (dragDouble("Здоровье (макс.)", "##maxHealth", maxHealth, 0.5, &kPositive, nullptr, "%.1f"))
        {
            next.maxHealth = maxHealth;
            next.health = std::min(next.health, maxHealth);
            changed = true;
        }
        double health = next.health;
        const double maximum = next.maxHealth;
        if (dragDouble("Здоровье", "##health", health, 0.5, &kZero, &maximum, "%.1f"))
        {
            next.health = health;
            next.life = health > 0.0 ? wos::LifeState::Alive : wos::LifeState::Dead;
            changed = true;
        }

        // Политика посмертного поведения.
        const wos::DeathPolicy policies[] = {wos::DeathPolicy::Remain, wos::DeathPolicy::Remove,
                                             wos::DeathPolicy::Ragdoll, wos::DeathPolicy::Animation};
        if (ImGui::BeginCombo("Смерть", wos::toString(next.deathPolicy)))
        {
            for (const wos::DeathPolicy policy : policies)
            {
                const bool current = policy == next.deathPolicy;
                if (ImGui::Selectable(wos::toString(policy), current) && !current)
                {
                    next.deathPolicy = policy;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }

        // Ссылки на модель и скелет.
        char model[512];
        if (editText("Модель", model, sizeof(model), next.model))
        {
            next.model = model;
            changed = true;
        }
        char skeleton[512];
        if (editText("Скелет", skeleton, sizeof(skeleton), next.skeleton))
        {
            next.skeleton = skeleton;
            changed = true;
        }
        ImGui::EndDisabled();
        if (!editable)
            layout::TextWrappedDisabled(kSimulationBlocked);

        // Сводка связей с плагинами: их параметры редактируются во вкладках плагинов (GUI § 8.2, § 9).
        ImGui::TextWrapped("Animation: клип %s, t = %.2f с, %s", orDash(next.animation.clip), next.animation.time,
                           next.animation.active ? "активный источник позы" : "не активна");
        ImGui::TextWrapped("Ragdoll: профиль %s, %s", orDash(next.ragdoll.profile),
                           next.ragdoll.active ? "активный источник позы" : "не активен");

        if (changed)
            editor_.setObjectState(character.id(), state);
    }

    void WorldPanel::drawShapeParameters(wos::CollisionShape& shape)
    {
        double halfExtents[3] = {shape.halfExtents.x, shape.halfExtents.y, shape.halfExtents.z};
        double radius = shape.radius;
        double halfHeight = shape.halfHeight;
        double offset[3] = {shape.offset.x, shape.offset.y, shape.offset.z};

        switch (shape.type)
        {
        case wos::CollisionShapeType::Box:
            if (dragDouble3("Полуразмеры, м", "##halfExtents", halfExtents, 0.01, &kMinimumSize))
                shape.halfExtents = osg::Vec3d(halfExtents[0], halfExtents[1], halfExtents[2]);
            break;
        case wos::CollisionShapeType::Sphere:
            if (dragDouble("Радиус, м", "##radius", radius, 0.01, &kMinimumSize))
                shape.radius = radius;
            break;
        case wos::CollisionShapeType::Capsule:
            if (dragDouble("Радиус, м", "##radius", radius, 0.01, &kMinimumSize))
                shape.radius = radius;
            if (dragDouble("Полудлина, м", "##halfHeight", halfHeight, 0.01, &kZero))
                shape.halfHeight = halfHeight;
            break;
        }
        if (dragDouble3("Смещение, м", "##offset", offset, 0.01))
            shape.offset = osg::Vec3d(offset[0], offset[1], offset[2]);
    }

    void WorldPanel::drawShapeSummary(const wos::CollisionShape& shape)
    {
        switch (shape.type)
        {
        case wos::CollisionShapeType::Box:
            ImGui::Text("Box %.2f × %.2f × %.2f м", shape.halfExtents.x * 2.0, shape.halfExtents.y * 2.0,
                        shape.halfExtents.z * 2.0);
            break;
        case wos::CollisionShapeType::Sphere:
            ImGui::BulletText("Sphere r = %.2f м", shape.radius);
            break;
        case wos::CollisionShapeType::Capsule:
            ImGui::BulletText("Capsule r = %.2f, h = %.2f м", shape.radius, shape.halfHeight * 2.0);
            break;
        }
    }

    void WorldPanel::drawPhysicalFields(const wos::PhysicalAsset& asset)
    {
        const bool editable = editor_.canEdit();
        wos::ObjectState state = asset.capture();
        wos::PhysicalAssetState& next = state.physical;
        bool changed = false;

        // Масса, физические параметры, коллизия, прочность (GUI § 8.3): в Edit задаётся
        // начальная прочность, в Pause редактируется текущая, в Simulation read-only.
        ImGui::BeginDisabled(!editable);
        double mass = next.physics.mass;
        if (dragDouble("Масса, кг", "##mass", mass, 0.1, &kPositive, nullptr, "%.2f"))
        {
            next.physics.mass = mass;
            changed = true;
        }
        double friction = next.physics.friction;
        if (dragDouble("Трение", "##friction", friction, 0.01, &kZero, &kOne, "%.2f"))
        {
            next.physics.friction = friction;
            changed = true;
        }
        double restitution = next.physics.restitution;
        if (dragDouble("Упругость", "##restitution", restitution, 0.01, &kZero, &kOne, "%.2f"))
        {
            next.physics.restitution = restitution;
            changed = true;
        }
        double linearDamping = next.physics.linearDamping;
        if (dragDouble("Демпфирование", "##linearDamping", linearDamping, 0.01, &kZero, nullptr, "%.3f"))
        {
            next.physics.linearDamping = linearDamping;
            changed = true;
        }
        double angularDamping = next.physics.angularDamping;
        if (dragDouble("Угловое демпфирование", "##angularDamping", angularDamping, 0.01, &kZero, nullptr, "%.3f"))
        {
            next.physics.angularDamping = angularDamping;
            changed = true;
        }

        const wos::CollisionShapeType types[] = {wos::CollisionShapeType::Box, wos::CollisionShapeType::Sphere,
                                                 wos::CollisionShapeType::Capsule};
        if (ImGui::BeginCombo("Коллизия", wos::toString(next.collision.type)))
        {
            for (const wos::CollisionShapeType type : types)
            {
                const bool current = type == next.collision.type;
                if (ImGui::Selectable(wos::toString(type), current) && !current)
                {
                    // Новый тип — с размерами по умолчанию, смещение сохраняется.
                    if (type == wos::CollisionShapeType::Box)
                        next.collision = wos::CollisionShape::box(osg::Vec3d(0.5, 0.5, 0.5), next.collision.offset);
                    else if (type == wos::CollisionShapeType::Sphere)
                        next.collision = wos::CollisionShape::sphere(0.5, next.collision.offset);
                    else
                        next.collision = wos::CollisionShape::capsule(0.5, 0.5, next.collision.offset);
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        drawShapeParameters(next.collision);
        ImGui::EndDisabled();
        if (!editable)
            layout::TextWrappedDisabled(kSimulationBlocked);

        double maxDurability = next.durability.maxDurability;
        ImGui::BeginDisabled(!editable);
        if (dragDouble("Прочность (макс.)", "##maxDurability", maxDurability, 0.5, &kPositive, nullptr, "%.1f"))
        {
            next.durability.maxDurability = maxDurability;
            next.durability.currentDurability = std::min(next.durability.currentDurability, maxDurability);
            changed = true;
        }
        double durability = next.durability.currentDurability;
        const double maximum = next.durability.maxDurability;
        if (dragDouble("Прочность", "##durability", durability, 0.5, &kZero, &maximum, "%.1f"))
        {
            next.durability.currentDurability = durability;
            changed = true;
        }
        ImGui::EndDisabled();
        if (!editable)
            layout::TextWrappedDisabled(kSimulationBlocked);

        // Состояние тела: им управляет симуляция — только просмотр (GUI § 8.3).
        ImGui::Separator();
        ImGui::Text("Скорость: %.2f м/с, угловая: %.2f рад/с", asset.physics.linearVelocity.length(),
                    asset.physics.angularVelocity.length());

        if (changed)
            editor_.setObjectState(asset.id(), state);
    }

    void WorldPanel::drawStaticFields(const wos::StaticAsset& asset)
    {
        wos::ObjectState state = asset.capture();
        bool changed = false;
        const bool editable = editor_.canEdit();

        // Ресурс, коллизионные свойства, участие в столкновениях (GUI § 8.4).
        ImGui::BeginDisabled(!editable);
        bool collidable = state.staticAsset.collidable;
        if (ImGui::Checkbox("Участвует в столкновениях", &collidable))
        {
            state.staticAsset.collidable = collidable;
            changed = true;
        }
        if (changed)
            editor_.setObjectState(asset.id(), state);
        ImGui::EndDisabled();
        if (!editable)
            layout::TextWrappedDisabled(kSimulationBlocked);

        ImGui::Text("Коллизионная модель: %zu фигур", asset.collisions.shapes.size());
        for (const wos::CollisionShape& shape : asset.collisions.shapes)
            drawShapeSummary(shape);
    }

    void WorldPanel::drawStructuralFields(const wos::StructuralAsset& asset)
    {
        // Ресурс строения, Transform и коллизионная модель; редактор секций не
        // предоставляется (GUI § 8.5). Шкалы прочности нет (GUI § 11).
        ImGui::Text("Коллизионная модель: %zu фигур — единый объект", asset.collisions.shapes.size());
        for (const wos::CollisionShape& shape : asset.collisions.shapes)
            drawShapeSummary(shape);
        layout::TextWrappedDisabled("Строение неделимо: секции и частичное разрушение не входят в версию 0.1.");
    }

    // --- Статус и диагностика (GUI § 12) ---------------------------------------------------------

    void WorldPanel::drawStatus()
    {
        const WorldEditor::Counts counts = editor_.counts();
        ImGui::Text("Режим: %s", editor_.modeText().c_str());
        ImGui::Text("Сцена: %s%s", editor_.sceneName().c_str(), editor_.isDirty() ? " — несохранённые изменения" : "");
        ImGui::Text("Объекты: %zu — Characters %zu, Physical %zu, Static %zu, Structural %zu", counts.total(),
                    counts.characters, counts.physical, counts.staticAssets, counts.structural);
        if (!editor_.message().empty())
            layout::TextWrappedDisabled(editor_.message().c_str());

        if (editor_.journal().empty())
        {
            ImGui::TextDisabled("Ошибок нет.");
            return;
        }
        ImGui::TextDisabled("Диагностика (новые сверху):");
        for (const std::string& line : editor_.journal())
            drawError(line);
    }

    // --- Модальные окна ---------------------------------------------------------------------------

    void WorldPanel::drawRenameModal()
    {
#if defined(SCENE3D_GUI_TESTS)
        renameVisible_ = false;
#endif
        if (renameRequested_)
        {
            renameRequested_ = false;
            ImGui::OpenPopup("Переименовать");
        }
        if (!ImGui::BeginPopupModal("Переименовать", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;
#if defined(SCENE3D_GUI_TESTS)
        renameVisible_ = true;
#endif
        const wos::WorldObject* object = editor_.world().find(renameTarget_);
        if (object == nullptr || !editor_.canEdit())
        {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }

        ImGui::Text("Переименовать %s (ObjectID %llu):", object->typeName(),
                    static_cast<unsigned long long>(object->id().value));
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputText("##rename", renameText_, sizeof(renameText_),
                                            ImGuiInputTextFlags_EnterReturnsTrue);
        const bool valid = renameText_[0] != '\0';
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("Переименовать") || (enter && valid))
        {
            editor_.rename(renameTarget_, renameText_);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Отмена"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    void WorldPanel::drawConfirmModal()
    {
#if defined(SCENE3D_GUI_TESTS)
        confirmVisible_ = false;
#endif
        const WorldEditor::Confirmation pending = editor_.pendingConfirmation();
        if (pending != WorldEditor::Confirmation::None && !confirmRequested_)
        {
            ImGui::OpenPopup("Подтверждение");
            confirmRequested_ = true;
        }
        if (!ImGui::BeginPopupModal("Подтверждение", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            confirmRequested_ = false;
            return;
        }
#if defined(SCENE3D_GUI_TESTS)
        confirmVisible_ = true;
#endif
        if (pending == WorldEditor::Confirmation::None)
        {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }

        // Подтверждение — явное действие пользователя; молчаливого сохранения нет.
        const auto finish = [this](bool accepted)
        {
            if (accepted)
                editor_.confirm();
            else
                editor_.cancelConfirmation();
            ImGui::CloseCurrentPopup();
        };

        switch (pending)
        {
        case WorldEditor::Confirmation::StopLosesChanges:
            ImGui::TextWrapped("Остановить моделирование? Несохранённые изменения после последнего Save "
                               "будут потеряны.\nЧтобы сохранить результаты: Отмена, затем Save (Ctrl+S).");
            if (ImGui::Button("Остановить"))
                finish(true);
            ImGui::SameLine();
            if (ImGui::Button("Отмена"))
                finish(false);
            break;
        case WorldEditor::Confirmation::LoadLosesChanges:
            ImGui::TextWrapped("Загрузить другую сцену? Несохранённые изменения текущей будут потеряны.");
            if (ImGui::Button("Загрузить…"))
                finish(true);
            ImGui::SameLine();
            if (ImGui::Button("Отмена"))
                finish(false);
            break;
        case WorldEditor::Confirmation::NewSceneLosesChanges:
            ImGui::TextWrapped("Создать новую сцену? Несохранённые изменения будут потеряны.");
            if (ImGui::Button("Создать"))
                finish(true);
            ImGui::SameLine();
            if (ImGui::Button("Отмена"))
                finish(false);
            break;
        case WorldEditor::Confirmation::PlaySaveOrCancel:
            ImGui::TextWrapped("Есть несохранённые изменения. Запустить моделирование можно только после "
                               "сохранения либо отменить запуск.");
            if (editor_.world().scenePath().empty())
            {
                // Сохранять некуда: Save As, затем Play.
                if (ImGui::Button("Сохранить как…"))
                    finish(true);
            }
            else if (ImGui::Button("Сохранить и запустить"))
            {
                finish(true);
            }
            ImGui::SameLine();
            if (ImGui::Button("Отмена"))
                finish(false);
            break;
        case WorldEditor::Confirmation::None:
            break;
        }
        ImGui::EndPopup();
    }

    void WorldPanel::drawFileDialog()
    {
#if defined(SCENE3D_GUI_TESTS)
        dialogVisible_ = false;
#endif
        const WorldEditor::FileDialog request = editor_.takeFileDialog();
        if (request != WorldEditor::FileDialog::None)
        {
            dialogMode_ = request;
            dialogFiles_ = editor_.sceneFiles();
            const std::filesystem::path directory = editor_.sceneDirectory().empty()
                                                      ? std::filesystem::path(".") : std::filesystem::path(editor_.sceneDirectory());
            const std::string suggested = request == WorldEditor::FileDialog::Load
                                                ? (dialogFiles_.empty() ? (directory / "scene.xml").string() : dialogFiles_.front())
                                                : (editor_.world().scenePath().empty() ? (directory / "scene.xml").string()
                                                                                       : editor_.world().scenePath());
            copyToBuffer(dialogPath_, sizeof(dialogPath_), suggested);
            ImGui::OpenPopup("Файл сцены");
        }
        if (!ImGui::BeginPopupModal("Файл сцены", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;
#if defined(SCENE3D_GUI_TESTS)
        dialogVisible_ = true;
#endif
        if (!editor_.canEdit())
        {
            // В Simulation файлы сцен недоступны (Engine_Logic § 7): диалог закрывается.
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }

        const bool loading = dialogMode_ == WorldEditor::FileDialog::Load;
        ImGui::Text(loading ? "Загрузить сцену: объекты мира будут заменены содержимым файла."
                            : "Сохранить сцену как новый файл.");
        if (loading && !dialogFiles_.empty())
        {
            // Файлы каталога сцен; выбор подставляет путь в поле.
            const std::string preview = basename(dialogPath_);
            if (ImGui::BeginCombo("##sceneFiles", preview.c_str()))
            {
                for (const std::string& file : dialogFiles_)
                {
                    if (ImGui::Selectable(basename(file).c_str(), file == dialogPath_))
                        copyToBuffer(dialogPath_, sizeof(dialogPath_), file);
                }
                ImGui::EndCombo();
            }
        }

        // В Pause сохраняется полное текущее состояние, включая результаты моделирования (GUI § 10).
        if (!loading && editor_.mode() == wos::SceneMode::Pause)
            layout::TextWrappedDisabled("Save в Pause записывает полное текущее состояние, включая результаты моделирования.");

        ImGui::SetNextItemWidth(600.0f);
        const bool enter = ImGui::InputText("Путь", dialogPath_, sizeof(dialogPath_), ImGuiInputTextFlags_EnterReturnsTrue);
        const bool valid = dialogPath_[0] != '\0';
        bool done = false;
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button(loading ? "Загрузить" : "Сохранить") || (enter && valid))
        {
            const std::string path = editor_.resolveScenePath(dialogPath_);
            done = loading ? editor_.loadScene(path) : editor_.saveSceneAs(path);
            if (done)
                ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Отмена"))
            ImGui::CloseCurrentPopup();

        // Результат последней операции — в самом окне: при ошибке окно остаётся открытым.
        if (!editor_.message().empty())
            layout::TextWrappedDisabled(editor_.message().c_str());
        ImGui::EndPopup();
    }
} // namespace app
