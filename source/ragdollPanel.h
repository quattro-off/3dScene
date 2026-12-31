#pragma once

// Панель подсистемы Ragdoll в редакторе 3dScene (спецификация GUI —
// docs/Ragdoll_GUI_Spec_v1.0.md). Панель — код приложения: с физикой
// взаимодействует только через IRagdollPlugin/RagdollManager и снимки
// состояния; физической логики и отрисовки сцены не содержит.
//
// Зависимости: открытые заголовки ragdoll/ и ragdollDebugDraw.h (флаги
// визуализации). Реализация (ragdollPanel.cpp) — Dear ImGui.
// Панель создаётся только при собранном плагине (SCENE3D_BUILD_RAGDOLL).

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ragdoll/ragdollProfile.h"
#include "ragdoll/ragdollTypes.h"

#include "ragdollDebugDraw.h"   // DebugDrawSettings

namespace ragdoll
{
    class IRagdollPlugin;
    class RagdollManager;
    class SkeletonAdapter;
}

namespace scene { class Scene; }

namespace app
{
    class RagdollPanel
    {
    public:
        // Хост сцены должен жить дольше панели: адаптер скелета панель берёт у
        // хоста в каждом кадре. Скелет заменяется вкладкой Animation, и тогда
        // адаптер пересоздаётся — хранить ссылку на прежний нельзя.
        // dataDirectory — каталог данных приложения (над каталогом исполняемого
        // файла), в нём ищутся профили; пуст — каталог профилей относительно
        // рабочего каталога приложения.
        explicit RagdollPanel(scene::Scene& host, const std::string& dataDirectory = {});

        // Фаза кадра: снимок состояния, FPS, проверка перечитывания профиля
        // и смены скелета (вызывается каждый кадр из app::EditorPanel).
        void prepare(ragdoll::IRagdollPlugin& plugin);

        // Виджеты вкладки «Ragdoll» (без окна и вкладок — док рисует
        // app::EditorPanel).
        void drawSections(ragdoll::RagdollManager& manager);

        // Снимок состояния для Debug Renderer (заполняется prepare()).
        const ragdoll::RagdollDebugData& debugData() const { return debug_; }
        const DebugDrawSettings& settings() const { return settings_; }

        // Геометрия каждого тела снимка — параллельно debugData().bodies: копия
        // коллайдера, длины сегмента и центра масс из профиля экземпляра, которому
        // принадлежит тело; nullopt — тело без геометрии. По значению, а не ссылкой
        // на профиль: панель может удалить экземпляр в той же фазе виджетов, в
        // которой собран снимок, а рисует кадр приложение позже.
        const std::vector<std::optional<debugdraw::BodyGeometry>>& bodyGeometry() const
        {
            return bodyGeometry_;
        }

        // Текущий профиль панели (для «Запустить Ragdoll» на вкладке Animation).
        const ragdoll::RagdollProfile& profile() const { return profile_; }
        bool profileLoaded() const { return profileLoaded_; }
        bool hasProfile() const { return profileLoaded_; }

        // Корневое тело профиля: родитель соединений и не ребёнок ни одного.
        static std::size_t rootBodyId(const ragdoll::RagdollProfile& profile);

    private:
        // Экземпляр в списке UI: номер выдаётся при первом появлении handle
        // в менеджере и не переиспользуется.
        struct InstanceInfo
        {
            ragdoll::RagdollHandle handle;
            std::string name;
        };

        struct UiState
        {
            std::vector<InstanceInfo> instances;   // в порядке менеджера
            ragdoll::RagdollHandle selected = ragdoll::RagdollHandle::invalid();
            uint32_t nextNumber = 1;

            std::vector<std::string> profileFiles;
            int profileChoice = 0;             // индекс в profileFiles
            std::string loadedPath;
            unsigned long long loadedWriteTime = 0;   // для перечитывания после правки

            int forceDirection = 0;
            double forceMagnitude = 100.0;

            bool showBodies = true;
            bool showColliders = true;
            bool showJoints = false;
            bool showMassCenters = false;
            bool showContacts = false;
            bool showContactNormals = false;

            std::string statusLine;            // сообщения об ошибках и действиях
        };

        void drawSystem(ragdoll::RagdollManager& manager);
        void drawInstances(ragdoll::RagdollManager& manager);
        void drawProfile();
        void drawControl(ragdoll::RagdollManager& manager);
        void drawEnvironment();
        void drawVisualization();
        void drawStats(ragdoll::RagdollManager& manager);
#if !defined(SCENE3D_BUILD_ANIMATION)
        // Загрузка скелета на вкладке Ragdoll: работает, когда вкладки Animation
        // нет (SCENE3D_BUILD_ANIMATION=OFF) --- плагину Ragdoll нужен скелет.
        void drawSkeleton();
        void scanSkeletonFiles();
#endif

        // Список экземпляров UI — из менеджера: новые handle получают имена,
        // исчезнувшие убираются, пропавшее выделение снимается.
        void syncInstances(ragdoll::RagdollManager& manager);

        void scanProfiles();
        void loadSelectedProfile();
        void rereadIfChangedExternally();
        void openExternalEditor();
        void handoverToAnimation(ragdoll::RagdollManager& manager);

        // Состояние экземпляра; PendingRemoval — экземпляр исчез (устаревший handle).
        static ragdoll::InstanceState stateOf(ragdoll::RagdollManager& manager,
                                              ragdoll::RagdollHandle handle);

        // Медиана интервалов между вызовами prepare() (FPS).
        double fpsMedian() const;

        UiState ui_;
        scene::Scene& host_;
        const std::string dataDirectory_;
        const std::string profilesDirectory_;
#if !defined(SCENE3D_BUILD_ANIMATION)
        std::vector<std::string> skeletonFiles_;   // *.xml каталога текущего скелета
        int skeletonChoice_ = 0;
#endif

        ragdoll::RagdollProfile profile_{};
        bool profileLoaded_ = false;
        std::size_t seenGeneration_ = 0;      // поколение скелета хоста

        ragdoll::RagdollDebugData debug_;
        std::vector<std::optional<debugdraw::BodyGeometry>> bodyGeometry_;
        DebugDrawSettings settings_;

        // FPS: интервалы между отрисовками, последние 30.
        std::chrono::steady_clock::time_point lastDraw_{};
        bool haveLastDraw_ = false;
        std::vector<double> frameIntervals_;

#if defined(SCENE3D_GUI_TESTS)
    public:
        // Белый ящик для gui_tests: загрузка профиля без щелчков ImGui (как
        // кнопка «Загрузить...»), передача в анимацию (как «Выполнить») и
        // доступ к UI-состоянию. Не является публичным API: компилируется
        // только в цели gui_tests (определение SCENE3D_GUI_TESTS).
        bool loadProfileForTests(const std::string& path);
        void handoverToAnimationForTests(ragdoll::RagdollManager& manager)
        {
            handoverToAnimation(manager);
        }
        const UiState& uiStateForTests() const { return ui_; }
#endif
    };
} // namespace app
