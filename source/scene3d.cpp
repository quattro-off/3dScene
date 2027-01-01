#include "skeleton.h"
#include "drawSkeleton.h"
#include "scene/Scene.h"
#include "sceneRender.h"

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
// Док-панель редактора: вкладки Animation и Ragdoll; только при собранной
// хотя бы одной подсистеме.
#include "dataDirectories.h"
#include "editorDock.h"
#endif

#include <iostream>
#include <string>

int main()
{
    // Хост сцены: скелет, плагин Ragdoll и стадия update(deltaTime) цикла.
    // На старте сцена пуста: скелет не загружается автоматически — его
    // загружают в редакторе (GUI v1.0 § 11.3).
    scene::Scene host;

    if (!host.initialize())
    {
        std::cerr << "Failed to initialize the ragdoll plugin\n";
        return 1;
    }

#if defined(SCENE3D_BUILD_RAGDOLL) || defined(SCENE3D_BUILD_ANIMATION)
    // Док-панель редактора (GUI v1.0 § 3, § 11): вкладки Animation и Ragdoll,
    // скелет и отладочная отрисовка Ragdoll — формы тел по профилю каждого
    // экземпляра.
    app::EditorDock dock(host, app::dataDirectory());

    // guiCallback.Draw() вызывается без аргументов: док сам достаёт плагин
    // и источник анимации из хоста.
    struct DockCallback
    {
        app::EditorDock& dock;
        void Draw() {
                dock.draw();
        }
    };
    DockCallback gui{dock};

    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo([&](glscene::Renderer& renderer) { dock.drawScene(renderer); }, gui
                        , [&](double deltaTime) { host.update(deltaTime); }) ? 0 : 1;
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
