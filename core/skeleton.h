#pragma once

#include <ed/string.h>
#include <ed/unordered_map.h>
#include <ed/vector.h>
#include <string>
#include "bone.h"


namespace osg
{
    class Matrixd;
    class Quatd;
}

namespace skel
{

    class Skeleton;


/* ------------------------------------------------------------------
 *  Skeleton – основной класс иерархии скелета.
 * ------------------------------------------------------------------*/
class Skeleton
{
public:
    // bones хранит указатели внутрь skeleton, поэтому почленное копирование
    // даёт копию с пустым деревом и чужими указателями.
    Skeleton(const Skeleton&) = delete;
    Skeleton& operator=(const Skeleton&) = delete;
    Skeleton() = default;

    osg::Vec3d world_root_position;          // позиция корня скелета в мировых координатах;
                                             // от него рисуется скелет и считаются мировые
                                             // позиции костей (getWorldPos)

    Bone                skeleton;         // дерево костей скелета
    ed::vector<Bone*>  bones;             // указатели на все кости (по порядку добавления)
    ed::unordered_map<ed::string, uint32_t>
        bone_names;        // id → индекс в bones
    ed::vector< ed::vector<uint32_t> >
        chains;            // цепочки от каждой кости к корню (индексы bones)


    /* ------------------------------------------------------------------
     *  Загрузка скелета из COLLADA‑файла.
     * ------------------------------------------------------------------*/
    // При повторном вызове заменяет ранее загруженный скелет.
    // Возвращает false, если файл не открылся или его структура некорректна.
    bool load(const ed::string& file_name);

    /* ------------------------------------------------------------------
     *  Загрузка скелета из JSON-файла — дубль load() для skeleton.json.
     * ------------------------------------------------------------------*/
    // Структура повторяет COLLADA-путь load(): COLLADA >
    // library_visual_scenes > visual_scene > node; каждый узел — объект с
    // id/name/sid/type, массивом matrix (16 чисел) и массивом node (дети).
    // Рекурсия — только в детей с type == "JOINT", как в load().
    // При повторном вызове заменяет ранее загруженный скелет.
    bool loadJson(const ed::string& file_name);

private:   

    /* ------------------------------------------------------------------
     *  Рекурсивный поиск цепочки кости.
     * ------------------------------------------------------------------*/
    bool chainBones(const Bone& bone,
        const ed::string& final_bone_id,
        ed::vector<uint32_t>& chain,
        bool b_first);

    /* ------------------------------------------------------------------
     *  Получаем мировую позицию кости.
     *  Реализация: цепочка от заданной кости к корню; позиция получается
     *  от корня складыванием смещений (длина + ориентация родителя).
     * ------------------------------------------------------------------*/
    osg::Vec3d getWorldPos(const Bone* bone);
    
};





    // Загружает скелет из COLLADA-файла в новый пустой объект. false --- файл не
    // прочитан, структура некорректна или есть нечисловые данные: текст причины в
    // error, skeleton пуст и его следует отбросить.
    bool loadSkeletonFile(const char* file_name, Skeleton& skeleton, std::string& error);

    // Дубль loadSkeletonFile для JSON-файла (skeleton.json): та же проверка
    // корректности (пустой скелет / нечисловые данные отбрасываются),
    // загрузка через Skeleton::loadJson.
    bool loadSkeletonJsonFile(const char* file_name, Skeleton& skeleton, std::string& error);

} // namespace osg
