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

namespace app
{
    class RagdollPanel
    {
    public:
        // Адаптер скелета должен жить дольше панели (владелец — сцена).
        explicit RagdollPanel(ragdoll::SkeletonAdapter& skeleton);

        // Фаза кадра: снимок состояния, FPS, проверка перечитывания профиля
        // (вызывается каждый кадр из app::EditorPanel).
        void prepare(ragdoll::IRagdollPlugin& plugin);

        // Виджеты вкладки «Ragdoll» (без окна и вкладок — док рисует
        // app::EditorPanel).
        void drawSections(ragdoll::RagdollManager& manager);

        // Снимок состояния для Debug Renderer (заполняется prepare()).
        const ragdoll::RagdollDebugData& debugData() const { return debug_; }
        const DebugDrawSettings& settings() const { return settings_; }
        const ragdoll::RagdollProfile& profile() const { return profile_; }
        bool profileLoaded() const { return profileLoaded_; }
        bool hasProfile() const { return profileLoaded_; }

        // Корневое тело профиля: родитель соединений и не ребёнок ни одного.
        // Нужен вкладке Animation для скорости корневого тела (GUI § 11.6).
        static std::size_t rootBodyId(const ragdoll::RagdollProfile& profile);

    private:
        // Экземпляр в списке UI: номер выдаётся при создании и не переиспользуется.
        struct InstanceInfo
        {
            ragdoll::RagdollHandle handle;
            std::string name;
        };

        struct UiState
        {
            std::vector<InstanceInfo> instances;
            int selected = -1;                 // индекс в instances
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
        ragdoll::SkeletonAdapter& skeleton_;

        ragdoll::RagdollProfile profile_{};
        bool profileLoaded_ = false;

        ragdoll::RagdollDebugData debug_;
        DebugDrawSettings settings_;

        // FPS: интервалы между отрисовками, последние 30.
        std::chrono::steady_clock::time_point lastDraw_{};
        bool haveLastDraw_ = false;
        std::vector<double> frameIntervals_;
    };
} // namespace app