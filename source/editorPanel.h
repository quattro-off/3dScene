#pragma once

// Док-панель редактора 3dScene: общее окно и вкладки (спецификация GUI
// v1.0 § 3, § 11). Владеет отрисовкой окна, вкладок и кнопки настроек;
// содержимое вкладок делегирует панелям Ragdoll и Animation.
//
// Ссылки на панели могут отсутствовать (подсистема не собрана) — тогда
// вкладка рисуется заглушкой.

#include <string>

namespace scene { class Scene; }
namespace app { class RagdollPanel; class AnimationPanel; }

namespace app
{
    class EditorPanel
    {
    public:
        explicit EditorPanel(scene::Scene& host) : host_(host) {}

        void attachRagdollPanel(RagdollPanel& panel) { ragdollPanel_ = &panel; }
        void attachAnimationPanel(AnimationPanel& panel) { animationPanel_ = &panel; }

        // Фаза кадра: подготовка обеих панелей и отрисовка дока.
        void draw();

    private:
        scene::Scene& host_;
        RagdollPanel* ragdollPanel_ = nullptr;
        AnimationPanel* animationPanel_ = nullptr;
        std::string settingsStatus_;

        // Ширина дока с прошлого кадра (0 — не задана, до первого кадра);
        // пользовательская ширина сохраняется между кадрами.
        float panelWidth_ = 0.0f;
    };
} // namespace app