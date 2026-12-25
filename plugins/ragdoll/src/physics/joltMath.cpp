#include "joltMath.h"

#include <type_traits>

namespace ragdoll
{
    namespace
    {
        // Матрица поворота с трансляцией: три столбца поворота --- с нулевой четвёртой
        // компонентой, четвёртый столбец --- положение в точности RVec3 (у DMat44 ---
        // DVec3, у Mat44 --- Vec4).
        template <typename Matrix>
        Matrix transformMatrix(const JPH::Vec4 (&rotation)[3], const osg::Matrixd& transform)
        {
            const JPH::RVec3 translation(JPH::Real(transform(3, 0)), JPH::Real(transform(3, 1)),
                                         JPH::Real(transform(3, 2)));
            if constexpr (std::is_same_v<Matrix, JPH::Mat44>)
                return Matrix(rotation[0], rotation[1], rotation[2], JPH::Vec4(translation));
            else
                return Matrix(rotation[0], rotation[1], rotation[2], translation);
        }
    }

    // Ориентации и векторы переносятся покомпонентно; матрица переносится
    // транспонированной: строки --- образы осей у osgMath, столбцы --- у Jolt,
    // трансляция переходит из последней строки Matrixd в четвёртый столбец RMat44.

    JPH::RVec3 toJolt(const osg::Vec3d& position)
    {
        return JPH::RVec3(JPH::Real(position[0]), JPH::Real(position[1]), JPH::Real(position[2]));
    }

    osg::Vec3d fromJolt(const JPH::RVec3& position)
    {
        return osg::Vec3d(double(position.GetX()), double(position.GetY()), double(position.GetZ()));
    }

    JPH::Quat toJolt(const osg::Quatd& orientation)
    {
        return JPH::Quat(float(orientation[0]), float(orientation[1]), float(orientation[2]),
                         float(orientation[3]));
    }

    osg::Quatd fromJolt(const JPH::Quat& orientation)
    {
        return osg::Quatd(orientation.GetX(), orientation.GetY(), orientation.GetZ(), orientation.GetW());
    }

    JPH::RMat44 toJolt(const osg::Matrixd& transform)
    {
        // Столбец c матрицы Jolt --- строка c матрицы osgMath.
        JPH::Vec4 rotation[3];
        for (int column = 0; column < 3; ++column)
            rotation[column] = JPH::Vec4(float(transform(column, 0)), float(transform(column, 1)),
                                         float(transform(column, 2)), 0.0f);
        return transformMatrix<JPH::RMat44>(rotation, transform);
    }

    osg::Matrixd fromJolt(const JPH::RMat44& transform)
    {
        const JPH::Mat44 rotation = transform.GetRotation();
        const JPH::RVec3 translation = transform.GetTranslation();

        osg::Matrixd result;
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column)
                result(row, column) = row == column ? 1.0 : 0.0;

        // Строка r матрицы osgMath --- столбец r матрицы Jolt.
        for (int axis = 0; axis < 3; ++axis)
        {
            const JPH::Vec3 image = rotation.GetColumn3(axis);
            result(axis, 0) = image.GetX();
            result(axis, 1) = image.GetY();
            result(axis, 2) = image.GetZ();
        }
        result(3, 0) = double(translation.GetX());
        result(3, 1) = double(translation.GetY());
        result(3, 2) = double(translation.GetZ());
        return result;
    }

    JPH::Vec3 toJoltDirection(const osg::Vec3d& value)
    {
        return JPH::Vec3(float(value[0]), float(value[1]), float(value[2]));
    }

    osg::Vec3d fromJoltDirection(const JPH::Vec3& value)
    {
        return osg::Vec3d(value.GetX(), value.GetY(), value.GetZ());
    }
} // namespace ragdoll
