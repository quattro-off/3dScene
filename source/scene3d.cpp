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

#include <filesystem>
#include <iostream>
#include <string>

namespace
{
    // Каталог данных приложения — над каталогом исполняемого файла (build/):
    // skeleton.xml и plugins/ragdoll/profiles/. Отсюда вкладка Animation
    // берёт список файлов скелета до первой загрузки. SDL_GetBasePath()
    // возвращает путь с конечным разделителем и владеет им сам.
    std::string dataDirectory()
    {
        const char* base = SDL_GetBasePath();
        if (base == nullptr)
            return std::string();
        const std::filesystem::path executableDirectory(base);
        return executableDirectory.parent_path().parent_path().string();
    }
}

int main()
{
    // Хост сцены: скелет, плагин Ragdoll и стадия update(deltaTime) цикла.
    // На старте сцена пуста: скелет не загружается автоматически — его
    // загружает подсистема анимации через вкладку Animation (GUI v1.0 § 11.3).
    scene::Scene host;

    if (!host.initialize())
    {
        std::cerr << "Failed to initialize the ragdoll plugin\n";
        return 1;
    }

    const std::string data = dataDirectory();

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
    // Док-панель редактора: вкладки Animation и Ragdoll (GUI v1.0 § 3, § 11).
    app::EditorPanel editor{host};
#if defined(SCENE3D_BUILD_RAGDOLL)
    app::RagdollPanel ragdoll{host, data};
    editor.attachRagdollPanel(ragdoll);
#endif
#if defined(SCENE3D_BUILD_ANIMATION)
    app::AnimationPanel animation{host, data};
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

    // Скелет и отладочная отрисовка Ragdoll: скелет рисуется, только если он
    // загружен; формы тел — по профилю каждого экземпляра.
    const auto drawScene = [&](glscene::Renderer& renderer)
    {
        if (host.skeletonCount() > 0)
            DrawSkeleton(renderer, *host.skeleton(0));
#if defined(SCENE3D_BUILD_RAGDOLL)
        app::DrawRagdollDebug(renderer, ragdoll.debugData(), ragdoll.settings(),
                              ragdoll.profilesPerBody());
#endif
    };
    const auto updateScene = [&](double deltaTime)
    {
        host.update(deltaTime);
    };

    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo(drawScene, gui, updateScene) ? 0 : 1;
#else
    // Без плагинов скелет загрузить некому: сцена остаётся пустой.
    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo(
        [&](glscene::Renderer& renderer)
        {
            if (host.skeletonCount() > 0)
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
