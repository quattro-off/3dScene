#pragma once

// Вкладка «Animation» редактора 3dScene (спецификация GUI v1.0 § 11) — GUI
// шаблона подсистемы анимации (Animation_Plugin_v1.0.md § 2.4). Код приложения:
// с ядром анимации (plugins/animation) и хостом сцены взаимодействует через
// scene::Scene и anim::AnimationSource; физической логики не содержит.
//
// Что работает — единственная реализованная возможность панели: секция
// «Скелет» (загрузка скелета подсистемой анимации, перезагрузка, возврат в
// bind-позу, дерево костей); загруженный скелет приложение показывает на сцене.
// Секции «Анимации» и «Проигрывание» — заглушки с зафиксированной компоновкой
// (загрузчик клипов в ядре есть, стадия 3 панели — не реализована);
// переходы к плагину Ragdoll работают: «Запустить Ragdoll» (§ 11.5) и в секции
// «Поза и скорость» — индикатор управления позой и скорость корневого тела
// в режиме Ragdoll (§ 11.6).
//
// Панель создаётся только при SCENE3D_BUILD_ANIMATION. Возможная привязка
// панели Ragdoll (source/ragdollPanel.h) даёт текущий профиль для кнопки
// «Запустить Ragdoll» и снимок отладки для скорости в режиме Ragdoll.

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

#include <osg/Vec3d>

#include "animation/animationPlayer.h"
#include "animation/animationSource.h"

namespace scene { class Scene; }
namespace app { class RagdollPanel; }

namespace app
{
    class AnimationPanel
    {
    public:
        // animationDirectory — каталог данных анимации (animations/ в каталоге
        // данных приложения): из него берётся список файлов скелета, пока скелет
        // не загружен; дальше — каталог текущего файла (GUI § 11.3.1).
        explicit AnimationPanel(scene::Scene& host, const std::string& animationDirectory = {});

        // Возможная привязка панели Ragdoll (профиль и снимок отладки);
        // ставится при собранном плагине.
        void attachRagdollPanel(RagdollPanel& panel) { ragdollPanel_ = &panel; }

        // Фаза кадра: проверка поколения, тик источника (до физического шага,
        // GUI § 11.7) и обновление скорости.
        void prepare(scene::Scene& host);

        // Виджеты вкладки (GUI § 11.2–11.6).
        void drawSections(scene::Scene& host);

    private:
        struct UiState
        {
            // Скелет (§ 11.3): выбор файла и строка статуса.
            std::vector<std::string> skeletonFiles;
            int skeletonChoice = 0;
            std::string skeletonDirectory;    // каталог просканированного списка
            std::string statusLine;
            std::size_t seenGeneration = 0;

            // Скорость (§ 11.6): конечная разность положения корневого тела
            // экземпляра Ragdoll между соседними снимками.
            osg::Vec3d velocity{};
            bool haveVelocity = false;

            // Последняя позиция корня — для конечной разности скорости.
            osg::Vec3d lastRootPosition{};
            bool haveLastRoot = false;
        };

        void drawSkeletonSection(scene::Scene& host);
        void drawClipsSection();
        void drawPlaybackSection(scene::Scene& host);
        void drawPoseSection(scene::Scene& host);

        // Загрузка файла через хост (GUI § 11.3.2) и приведение состояния
        // панели к новому скелету; false — текст причины в строке статуса.
        bool loadSkeletonFile(scene::Scene& host, const std::string& path);

        // Скелет заменён вне панели: состояние — новому скелету.
        void syncGeneration(scene::Scene& host);
        void scanSkeletonFiles(scene::Scene& host);
        void updateVelocity(scene::Scene& host, double frameDt);

        scene::Scene& host_;
        RagdollPanel* ragdollPanel_ = nullptr;
        const std::string animationDirectory_;
        UiState ui_;

        // Интервал между prepare() — тик источника и конечная разность.
        std::chrono::steady_clock::time_point lastPrepare_{};
        bool haveLastPrepare_ = false;

#if defined(SCENE3D_GUI_TESTS)
    public:
        // Белый ящик: доступ к UI-состоянию для gui_tests (спецификация GUI
        // v1.0 § 11) — список файлов скелета и строка статуса. Не является
        // публичным API: компилируется только в цели gui_tests (определение
        // SCENE3D_GUI_TESTS).
        UiState& uiStateForTests() { return ui_; }

        // Дерево костей без виджетов секции (gui_tests): ItemAdd очищает
        // флаги NextItemData у каждого элемента, поэтому SetNextItemOpen
        // должно стоять непосредственно перед первым TreeNode — промежуточные
        // виджеты секции «съели» бы его.
        void drawBoneTreeForTests(scene::Scene& host);
#endif
    };
} // namespace app
