#include "animation/animationSkeleton.h"

#include <string>

#include "bone.h"
#include "mathCompat.h"
#include "skeleton.h"

namespace anim
{
    namespace
    {
        // Длина и ориентация кости и всех её потомков конечны: нечисловые
        // данные из файла не должны попасть в прямую кинематику и физику.
        bool bonesAreFinite(const skel::Bone& bone)
        {
            if (!osg::isFinite(bone.get_length()) || !osg::isValid(bone.get_orientation()))
                return false;

            for (const skel::Bone& child : bone.get_child())
            {
                if (!bonesAreFinite(child))
                    return false;
            }
            return true;
        }
    }

    bool loadSkeleton(const std::string& path, skel::Skeleton& skeleton, std::string& error)
    {
        if (path.empty())
        {
            error = "не задан путь к файлу скелета";
            return false;
        }

        // Skeleton::load() сам разбирает файл и оставляет скелет пустым при ошибке.
        if (!skeleton.load(path.c_str()))
        {
            error = "не удалось загрузить скелет: " + path
                  + " (файл не прочитан или не является COLLADA-сценой с костями)";
            return false;
        }

        if (skeleton.bones.empty() || !osg::isFinite(skeleton.world_root_position)
            || !bonesAreFinite(skeleton.skeleton))
        {
            error = "скелет некорректен: " + path
                  + " (нет костей или встречаются нечисловые данные)";
            return false;
        }

        error.clear();
        return true;
    }
} // namespace anim
