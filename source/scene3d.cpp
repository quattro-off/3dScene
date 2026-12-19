#include "skeleton.h"
#include "drawSkeleton.h"
#include "sceneRender.h"

#include <iostream>

int main()
{
    skel::Skeleton sk;
    const ed::string skeletonFile = "../skeleton.xml";
    if (!sk.load(skeletonFile))
    {
        std::cerr << "Failed to load skeleton: " << skeletonFile
                  << " (start the program from the build directory)\n";
        return 1;
    }

    // false - окно или контекст OpenGL 3.3 создать не удалось.
    return RunSceneDemo(
        [&](glscene::Renderer& renderer)
        {
            DrawSkeleton(renderer, sk);
        }
    ) ? 0 : 1;
}
