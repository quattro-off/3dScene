#include "joltMath.h"

// Каркас: преобразования не реализованы. Правила переноса — в заголовке joltMath.h.

namespace ragdoll
{
    JPH::RVec3 toJolt(const osg::Vec3d&)
    {
        return {};    // TODO(этап 2): покомпонентный перенос.
    }

    osg::Vec3d fromJolt(const JPH::RVec3&)
    {
        return {};    // TODO(этап 2): покомпонентный перенос.
    }

    JPH::Quat toJolt(const osg::Quatd&)
    {
        return {};    // TODO(этап 2): покомпонентный перенос.
    }

    osg::Quatd fromJolt(const JPH::Quat&)
    {
        return {};    // TODO(этап 2): покомпонентный перенос.
    }

    JPH::RMat44 toJolt(const osg::Matrixd&)
    {
        return {};    // TODO(этап 2): транспонированная матрица.
    }

    osg::Matrixd fromJolt(const JPH::RMat44&)
    {
        return {};    // TODO(этап 2): транспонированная матрица.
    }

    JPH::Vec3 toJoltDirection(const osg::Vec3d&)
    {
        return {};    // TODO(этап 2): покомпонентный перенос с приведением к float.
    }

    osg::Vec3d fromJoltDirection(const JPH::Vec3&)
    {
        return {};    // TODO(этап 2): покомпонентный перенос.
    }
} // namespace ragdoll
