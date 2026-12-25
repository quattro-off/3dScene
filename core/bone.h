#pragma once

#include <osg/Matrixd>
#include "ed/string.h"
#include <ed/list.h>

namespace skel
{


/* ------------------------------------------------------------------
 *  Bone – простая структура для хранения информации о кости.
 * ------------------------------------------------------------------*/
class Bone
{
    
    ed::string                 id;   // уникальный идентификатор (атрибут id)
    osg::Vec3d             length;   // смещение сустава кости от сустава родителя (в системе родителя)
    osg::Quatd        orientation;   // ориентация относительно родительской кости
    osg::Matrixd              pos;   // матрица узла в записи OSG: поворот orientation и смещение length (трансляция — в последней строке, блок поворота — как у makeRotate)
    
    /* Дочерние кости, хранятся по значению. */
    ed::list<Bone>    child;

public:

    Bone() = default;

    /* Кости хранятся в дереве по значению, а Skeleton::bones обращается
     * к ним по указателям, поэтому копировать кость нельзя —
     * только перемещать. */
    Bone(const Bone&) = delete;
    Bone& operator=(const Bone&) = delete;
    Bone(Bone&&) = default;
    Bone& operator=(Bone&&) = default;

    /* Поиск кости по id в дереве. */
    Bone* getBoneById(const ed::string& bone_id)
    {
        if (bone_id == id) return this;

        for (auto& c : child)
        {
            auto rez = c.getBoneById(bone_id);
            if (rez) return rez;
        }
        return nullptr;
    }

    /* Поля кости закрыты: чтение — через get_*, изменение — через set_*. */

    const ed::string& get_id() const
    {
        return id;
    }

    const osg::Vec3d& get_length() const
    {
        return length;
    }

    const osg::Quatd& get_orientation() const
    {
        return orientation;
    }

    /* Дочерние кости. */
    ed::list<Bone>& get_child()
    {
        return child;
    }

    const ed::list<Bone>& get_child() const
    {
        return child;
    }

    void set_id(const ed::string& bone_id)
    {
        id = bone_id;
    }

    /* Смещение записывается и в строку трансляции матрицы pos. */
    void set_length(const osg::Vec3d& offset)
    {
        length = offset;
        pos.setTrans(length);
    }

    /* Матрица pos пересобирается: поворот — из новой ориентации, трансляция —
     * из length; обе части в записи OSG (makeRotate записывает блок поворота
     * в ней и сбрасывает остальное). */
    void set_orientation(const osg::Quatd& q)
    {
        orientation = q;
        pos.makeRotate(q);
        pos.setTrans(length);
    }
};
}
