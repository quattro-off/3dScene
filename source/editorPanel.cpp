#include "editorPanel.h"

#include "scene/Scene.h"
#include "panelLayout.h"
#include "imgui.h"
#include "imgui_internal.h"

#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdollPanel.h"
#include "ragdoll/iRagdollPlugin.h"
#include "ragdoll/ragdollManager.h"
#endif

#if defined(SCENE3D_BUILD_ANIMATION)
#include "animationPanel.h"
#endif

namespace app
{
    void EditorPanel::draw()
    {
        // Подготовка панелей в фазе виджетов: снимки состояния и тик плеера
        // до физического шага кадра (GUI § 11.7, § 12).
#if defined(SCENE3D_BUILD_RAGDOLL)
        if (ragdollPanel_ != nullptr)
        {
            if (ragdoll::IRagdollPlugin* plugin = host_.plugin())
                ragdollPanel_->prepare(*plugin);
        }
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
        if (animationPanel_ != nullptr)
            animationPanel_->prepare(host_);
#endif

        // Правый док-панель (GUI § 3): ширина настраивается пользователем
        // ручкой изменения размера, панель прижата к правому краю экрана;
        // минимум по ширине зажат (panelLayout.h).
        const ImGuiIO& io = ImGui::GetIO();
        const float scale = io.DisplayFramebufferScale.x;
        const float defaultWidth = 360.0f * scale;
        const ImVec2 work = ImGui::GetMainViewport()->Size;
        const float minWidth = ImMin(layout::kPanelMinWidth * scale, work.x * 0.6f);

        const float width = panelWidth_ > 0.0f ? panelWidth_ : defaultWidth;
        ImGui::SetNextWindowPos(ImVec2(work.x - width, 0.0f), ImGuiCond_Always);
        if (panelWidth_ <= 0.0f)
            ImGui::SetNextWindowSize(ImVec2(defaultWidth, work.y), ImGuiCond_FirstUseEver);
        else if (panelWidth_ < minWidth)
            ImGui::SetNextWindowSize(ImVec2(minWidth, work.y), ImGuiCond_Always);

        if (!ImGui::Begin("Editor panel", nullptr,
                          ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                          ImGuiWindowFlags_NoCollapse))
        {
            ImGui::End();
            return;
        }

        if (ImGui::BeginTabBar("##editorTabs", ImGuiTabBarFlags_FittingPolicyResizeDown))
        {
            // Animation — первая вкладка и активна по умолчанию (GUI § 3, § 11.8.7).
            if (ImGui::BeginTabItem("Animation"))
            {
#if defined(SCENE3D_BUILD_ANIMATION)
                if (animationPanel_ != nullptr)
                    animationPanel_->drawSections(host_);
                else
                    ImGui::TextDisabled("Подсистема анимации не собрана.");
#else
                ImGui::TextDisabled("Подсистема анимации не собрана. Скелет загружается на вкладке Ragdoll.");
#endif
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Ragdoll"))
            {
#if defined(SCENE3D_BUILD_RAGDOLL)
                if (ragdollPanel_ != nullptr)
                {
                    if (ragdoll::IRagdollPlugin* plugin = host_.plugin())
                        ragdollPanel_->drawSections(plugin->manager());
                    else
                        ImGui::TextDisabled("Плагин Ragdoll не инициализирован.");
                }
                else
                {
                    ImGui::TextDisabled("Панель Ragdoll не привязана.");
                }
#else
                ImGui::TextDisabled("Вкладка Ragdoll — пустая в версии 1.0.");
#endif
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        // Кнопка настроек: шрифт панели (Roboto Medium) не содержит значка
        // шестерёнки, поэтому текстовая (GUI § 3).
        if (ImGui::Button("Настройки"))
            settingsStatus_ = "Настройки редактора — не реализованы в версии 1.0";
        if (!settingsStatus_.empty())
            ImGui::TextDisabled("%s", settingsStatus_.c_str());

        // Ширина на следующий кадр: панель прижата к правому краю, а её
        // ширину пользователь меняет ручкой изменения размера ImGui.
        panelWidth_ = ImGui::GetWindowWidth();

        ImGui::End();
    }
} // namespace app