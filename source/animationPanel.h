#pragma once

// Вкладка «Animation» редактора 3dScene (спецификация GUI v1.0 § 11):
// скелет, анимации, проигрывание, поза и скорость. Код приложения: с ядром
// анимации (plugins/animation) и хостом сцены взаимодействует через
// AnimationSource/Skeleton; физической логики не содержит.
//
// Панель создаётся только при SCENE3D_BUILD_ANIMATION. Возможная привязка
// панели Ragdoll (source/ragdollPanel.h) даёт профиль для кнопки «Запустить
// Ragdoll» и снимок отладки для скорости в режиме Ragdoll.

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

#include <osg/Vec3d>

#include "animation/animationPlayer.h"
#include "animation/animationSource.h"

namespace scene { class Scene; }
namespace ragdoll { class IRagdollPlugin; class RagdollManager; class SkeletonAdapter; }
namespace app { class RagdollPanel; }

namespace app
{
    class AnimationPanel
    {
    public:
        explicit AnimationPanel(scene::Scene& host);

        // Возможная привязка панели Ragdoll (профиль и снимок отладки);
        // ставится при собранном плагине.
        void attachRagdollPanel(RagdollPanel& panel) { ragdollPanel_ = &panel; }

        // Фаза кадра: проверка поколения, тик плеера (до физического шага,
        // GUI § 11.7) и обновление скорости.
        void prepare(scene::Scene& host);

        // Виджеты вкладки (GUI § 11.2–11.6).
        void drawSections(scene::Scene& host);

    private:
        struct UiState
        {
            // Выбор скелета (§ 11.3.1).
            std::vector<std::string> skeletonFiles;
            int skeletonChoice = 0;

            // Анимации (§ 11.4).
            std::vector<std::string> clipFiles;       // каталог animations/
            int clipFileChoice = 0;
            std::vector<anim::AnimationClip> clips;   // загруженные клипы
            int clipChoice = 0;

            // Проигрывание (§ 11.5).
            double speed = 1.0;
            bool loop = false;

            // Поза и скорость (§ 11.6).
            osg::Vec3d velocity{};
            bool haveVelocity = false;

            std::string statusLine;
            std::size_t seenGeneration = 0;

            // Последняя позиция корня — для конечной разности скорости.
            osg::Vec3d lastRootPosition{};
            bool haveLastRoot = false;
        };

        void drawSkeletonSection(scene::Scene& host);
        void drawClipsSection(scene::Scene& host);
        void drawPlaybackSection(scene::Scene& host);
        void drawPoseSection(scene::Scene& host);

        void resetForNewSkeleton(scene::Scene& host);
        void scanSkeletonFiles(scene::Scene& host);
        void updateVelocity(scene::Scene& host, double frameDt);

        scene::Scene& host_;
        RagdollPanel* ragdollPanel_ = nullptr;
        UiState ui_;

        // Интервал между prepare() — тик плеера и конечная разность.
        std::chrono::steady_clock::time_point lastPrepare_{};
        bool haveLastPrepare_ = false;

#if defined(SCENE3D_GUI_TESTS)
    public:
        // Белый ящик: доступ к UI-состоянию для gui_tests (спецификация GUI
        // v1.0 § 11) — установка списка клипов и проверка сброса при смене
        // поколения. Не является публичным API: компилируется только в цели
        // gui_tests (определение SCENE3D_GUI_TESTS).
        UiState& uiStateForTests() { return ui_; }

        // Дерево костей без виджетов секции (gui_tests): ItemAdd очищает
        // флаги NextItemData у каждого элемента, поэтому SetNextItemOpen
        // должно стоять непосредственно перед первым TreeNode — промежуточные
        // виджеты секции «съели» бы его.
        void drawBoneTreeForTests(scene::Scene& host);
#endif
    };
} // namespace app