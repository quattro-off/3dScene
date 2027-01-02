#pragma once

// Панель редактора WOS (GUI v0.1 § 3–§ 13): главное меню, панель режимов, правая
// док-колонка с вкладкой World — иерархия объектов, свойства объекта, статус и
// диагностика — и модальные окна подтверждений и файла сцены. Код приложения: с миром
// работает только через app::WorldEditor и публичные API WOS по устойчивым ObjectID;
// физической, анимационной и игровой логики не содержит (GUI § 1, § 14.11).
// GUI принадлежит приложению редактора, не ядрам плагинов (GUI § 2.1).
//
// Dear ImGui; без SDL — компилируется и в gui_tests с headless ImGui.

#include <cstddef>
#include <string>
#include <vector>

#include <osg/Vec3d>

#include "worldEditor.h"

namespace wos { class WorldObject; class Character; class PhysicalAsset; class StaticAsset; class StructuralAsset; }

namespace app
{
    class WorldPanel
    {
    public:
        // Редактор должен жить дольше панели.
        explicit WorldPanel(WorldEditor& editor);

        // Фаза виджетов кадра (после BeginFrame()): меню, тулбар, док, модальные окна.
        void draw();

        // Высота меню и тулбара (экранные единицы): viewport начинается ниже.
        float topHeight() const { return topHeight_; }

    private:
        // Кнопка действия: недоступна — с пояснением (GUI § 2.6).
        bool actionButton(const char* label, WorldEditor::EditorAction action, const char* tooltip = nullptr);
        // Пункт меню с горячей клавишей и пояснением, если недоступен.
        void menuItem(const char* label, const char* shortcut, WorldEditor::EditorAction action);
        bool toolButton(const char* label, const char* shortcut, WorldEditor::Tool tool);
        // Кнопка иерархии (создание, переименование); прямоугольник — для gui_tests.
        bool createButton(const char* label);

        void drawMainMenu();
        void drawToolbar();
        void drawDock();
        void drawHierarchy();
        void drawObjectRow(const wos::WorldObject& object);
        void drawProperties(const wos::WorldObject& object);
        void drawTransform(const wos::WorldObject& object);
        void drawCommonFields(const wos::WorldObject& object);
        void drawCharacterFields(const wos::Character& character);
        void drawPhysicalFields(const wos::PhysicalAsset& asset);
        void drawShapeParameters(wos::CollisionShape& shape);
        void drawShapeSummary(const wos::CollisionShape& shape);
        void drawStaticFields(const wos::StaticAsset& asset);
        void drawStructuralFields(const wos::StructuralAsset& asset);
        void drawStatus();
        void drawRenameModal();
        void drawConfirmModal();
        void drawFileDialog();

        WorldEditor& editor_;

        float panelWidth_ = 0.0f;
        float topHeight_ = 0.0f;

        // Диалог «Переименовать».
        wos::ObjectID renameTarget_ = wos::ObjectID::invalid();
        char renameText_[128] = {};
        bool renameRequested_ = false;      // открытие — в drawRenameModal(): тот же стек ID, что у BeginPopupModal

        // Диалог файла сцены (Load / Save As).
        WorldEditor::FileDialog dialogMode_ = WorldEditor::FileDialog::None;
        char dialogPath_[1024] = {};
        std::vector<std::string> dialogFiles_;

        // Окно подтверждения открывается один раз на запрос редактора.
        bool confirmRequested_ = false;

        // Непрерывные углы Эйлера инспектора (без скачков на 180°).
        wos::ObjectID eulerId_ = wos::ObjectID::invalid();
        osg::Vec3d lastEuler_;

#if defined(SCENE3D_GUI_TESTS)
    public:
        // Белый ящик для gui_tests: строки иерархии с экранными прямоугольниками
        // (для щелчков), кнопки создания и переименования, видимость модальных
        // окон. Не публичный API.
        struct TreeRow
        {
            std::string name;
            wos::ObjectID id;
            float minX = 0.0f, minY = 0.0f, maxX = 0.0f, maxY = 0.0f;
        };
        const std::vector<TreeRow>& treeRowsForTests() const { return treeRows_; }
        // Прямоугольник кнопки по подписи последнего кадра; nullptr — кнопки не было.
        const TreeRow* buttonRowForTests(const char* label) const;
        bool confirmModalVisibleForTests() const { return confirmVisible_; }
        bool fileDialogVisibleForTests() const { return dialogVisible_; }
        bool renameModalVisibleForTests() const { return renameVisible_; }
    private:
        std::vector<TreeRow> treeRows_;
        std::vector<TreeRow> buttons_;
        bool confirmVisible_ = false;
        bool dialogVisible_ = false;
        bool renameVisible_ = false;
#endif
    };
} // namespace app
