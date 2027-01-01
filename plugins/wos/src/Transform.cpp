#include "wos/Transform.h"

#include <osg/mathCompat.h>

namespace wos
{
    bool Transform::validate(std::string* reason) const
    {
        if (!osg::isFinite(position))
        {
            if (reason != nullptr)
                *reason = "position: нечисловое значение";
            return false;
        }
        if (!osg::isValid(rotation))
        {
            if (reason != nullptr)
                *reason = "rotation: нулевой или нечисловой кватернион";
            return false;
        }
        if (!osg::isFinite(scale) || !(scale.x > 0.0) || !(scale.y > 0.0) || !(scale.z > 0.0))
        {
            if (reason != nullptr)
                *reason = "scale: каждый компонент конечен и больше нуля";
            return false;
        }
        if (reason != nullptr)
            reason->clear();
        return true;
    }

    Transform Transform::normalized() const
    {
        Transform result = *this;
        if (osg::isValid(result.rotation))
            osg::normalize(result.rotation);
        else
            result.rotation = osg::Quatd();
        return result;
    }

    osg::Matrixd Transform::matrix() const
    {
        // Матрица поворота (трансляция нулевая), затем масштаб её строк — в записи
        // с векторами-строками это масштаб, применяемый до поворота, — затем перенос.
        osg::Matrixd result(rotation);
        result.preMultScale(scale);
        result.setTrans(position);
        return result;
    }
} // namespace wos
