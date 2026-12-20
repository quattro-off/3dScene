#include "skeleton.h"
#include "drawSkeleton.h"
#include "scene/Scene.h"
#include "sceneRender.h"

#include <iostream>

int main()
{
    // Хост сцены: скелет, плагин Ragdoll и стадия update(deltaTime) цикла.
    scene::Scene host;

    const char* skeletonFile = "../skeleton.xml";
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
}
