#include "animation/animationSkeleton.h"

#include "skeleton.h"

namespace anim
{
    bool loadSkeleton(const std::string& path, skel::Skeleton& skeleton, std::string& error)
    {
        // Разбор и проверка файла --- в ядре проекта (skel::loadSkeletonFile):
        // скелет нужен и без подсистемы анимации.
        return skel::loadSkeletonFile(path.c_str(), skeleton, error);
    }
} // namespace anim
