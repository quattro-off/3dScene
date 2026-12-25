#include "skeleton.h"
#include "drawSkeleton.h"
#include "scene/Scene.h"
#include "sceneRender.h"

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
#include "editorPanel.h"
#endif
#if defined(SCENE3D_BUILD_RAGDOLL)
#include "ragdollDebugDraw.h"
#include "ragdollPanel.h"
#include "ragdoll/iRagdollPlugin.h"
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
#include "animationPanel.h"
#endif

#include <iostream>

int main(int argc, char** argv)
{
    // Путь скелета: аргумент командной строки или значение по умолчанию
    // (спецификация GUI v1.0 § 11.3.1).
    const char* skeletonFile = argc > 1 ? argv[1] : "../skeleton.xml";

    // Хост сцены: скелет, плагин Ragdoll и стадия update(deltaTime) цикла.
    scene::Scene host;

    if (!host.addSkeleton(skeletonFile))
    {
        std::cerr << "Failed to load skeleton: " << skeletonFile
                  << " (start the program from the build directory)\n";
        return 1;
    }

    if (!host.initialize())
    {
        std::cerr << "Failed to initialize the ragdoll plugin\n";
        return 1;
    }

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
    // Док-панель редактора: вкладки Animation и Ragdoll (GUI v1.0 § 3, § 11).
    app::EditorPanel editor{host};
#if defined(SCENE3D_BUILD_RAGDOLL)
    app::RagdollPanel ragdoll{*host.skeletonAdapter(0)};
    editor.attachRagdollPanel(ragdoll);
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
    app::AnimationPanel animation{host};
#if defined(SCENE3D_BUILD_RAGDOLL)
    animation.attachRagdollPanel(ragdoll);
#endif
    editor.attachAnimationPanel(animation);
#endif

    // guiCallback.Draw() вызывается без аргументов: док сам достаёт плагин
    // и источник анимации из хоста.
    struct EditorCallback
    {
        app::EditorPanel& editor;
        void Draw() {
                editor.draw(); 
        }
    };
    EditorCallback gui{editor};

    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo(
        [&](glscene::Renderer& renderer)
        {
            DrawSkeleton(renderer, *host.skeleton(0));
#if defined(SCENE3D_BUILD_RAGDOLL)
            app::DrawRagdollDebug(renderer, ragdoll.debugData(), ragdoll.settings(),
                                  &ragdoll.profile());
#endif
        },
        gui,
        [&](double deltaTime)
        {
            host.update(deltaTime);
        }
    ) ? 0 : 1;
#else
    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo(
        [&](glscene::Renderer& renderer)
        {
            DrawSkeleton(renderer, *host.skeleton(0));
        },
        NoPanel{},
        [&](double deltaTime)
        {
            host.update(deltaTime);
        }
    ) ? 0 : 1;
#endif
}