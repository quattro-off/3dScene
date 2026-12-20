#pragma once

// Математический адаптер osgMath <-> Jolt Physics (спецификация § 2.2) —
// единственное место, где типы двух библиотек встречаются вместе. В остальном
// коде плагина прямые преобразования между ними не выполняются.
//
// osgMath: точка умножается на матрицу справа (v * M), трансляция — в последней
// строке, произведение a * b — «сначала a, потом b».
// Jolt Physics: столбцовые векторы, трансляция — в четвёртом столбце, произведение
// кватернионов — в порядке Гамильтона («сначала b, потом a»). Ориентации и
// векторы переносятся покомпонентно, матрица — транспонированной.

#include <Jolt/Jolt.h>

#include <osg/Matrixd>
#include <osg/Quatd>
#include <osg/Vec3d>

namespace ragdoll
{
    // Положения: JPH::RVec3 (в режиме двойной точности — DVec3).
    JPH::RVec3 toJolt(const osg::Vec3d& position);
    osg::Vec3d fromJolt(const JPH::RVec3& position);

    // Ориентации: компоненты (x, y, z, w) совпадают.
    JPH::Quat toJolt(const osg::Quatd& orientation);
    osg::Quatd fromJolt(const JPH::Quat& orientation);

    // Однородные преобразования: Matrixd -> RMat44, матрица переносится
    // транспонированной.
    JPH::RMat44 toJolt(const osg::Matrixd& transform);
    osg::Matrixd fromJolt(const JPH::RMat44& transform);

    // Скорости, силы и импульсы: внутри Jolt они одинарной точности (JPH::Vec3),
    // потеря точности происходит только на границе с движком.
    JPH::Vec3 toJoltDirection(const osg::Vec3d& value);
    osg::Vec3d fromJoltDirection(const JPH::Vec3& value);
} // namespace ragdoll
