#include "ragdoll/poseConverter.h"

#include <osg/mathCompat.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ragdoll
{
    // Все функции --- чистая математика в записи osgMath; на границе с Jolt
    // используются только joltMath.h.

    namespace
    {
        // Единичный кватернион либо тождественный поворот (для нулевого или нечислового).
        osg::Quatd unit(const osg::Quatd& q)
        {
            const double length = q.length();
            if (!(length > 1.0e-12)) return osg::Quatd();
            return q / length;
        }

        // Единичный вектор либо нулевой (для нулевого и нечислового).
        osg::Vec3d unit(const osg::Vec3d& v)
        {
            const double length = v.length();
            if (!(length > 1.0e-12)) return osg::Vec3d();
            return v / length;
        }

        // Единичный кватернион с заданными образами осей: образ оси X записывается
        // в первую строку матрицы поворота osgMath (v * M), Y --- во вторую, Z --- в третью.
        osg::Quatd rotationFromAxes(const osg::Vec3d& imageX, const osg::Vec3d& imageY,
                                    const osg::Vec3d& imageZ)
        {
            const osg::Vec3d* images[3] = {&imageX, &imageY, &imageZ};
            osg::Matrixd rotation;
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                    rotation(row, column) = (*images[row])[column];

            return osg::quatFromMatrix(rotation);
        }
    }

    AnatomicalAxes PoseConverter::jointAxes(const osg::Vec3d& segmentDirection,
                                            const osg::Vec3d& forward,
                                            const osg::Vec3d& up)
    {
        AnatomicalAxes axes;
        axes.segment = unit(segmentDirection);
        const osg::Vec3d f = unit(forward);
        const osg::Vec3d u = unit(up);

        // Сгибание: поворот вокруг s x f; при положительном угле конец сегмента уходит
        // к forward. Если сегмент смотрит вперёд, ось строится по up.
        osg::Vec3d flexion = axes.segment ^ f;
        if (flexion.length2() < 1.0e-12) flexion = axes.segment ^ u;
        axes.flexion = unit(flexion);

        // Отведение: поворот вокруг s x l, l = up x f --- «влево» персонажа.
        const osg::Vec3d left = u ^ f;
        axes.lateral = unit(axes.segment ^ left);
        return axes;
    }

    osg::Vec3d PoseConverter::hingeAxis(const osg::Vec3d& parentSegmentDirection,
                                        const osg::Vec3d& forward, HingeBend bend)
    {
        const osg::Vec3d parent = unit(parentSegmentDirection);
        const osg::Vec3d f = unit(forward);
        return bend == HingeBend::Forward ? unit(parent ^ f) : unit(f ^ parent);
    }

    bool PoseConverter::jointFrame(const AnatomicalAxes& axes, JointFrame& frame)
    {
        const osg::Vec3d twist = unit(axes.segment);
        osg::Vec3d flexion = unit(axes.flexion);
        const osg::Vec3d lateral = unit(axes.lateral);
        if (twist.length2() < 0.5 || flexion.length2() < 0.5 || lateral.length2() < 0.5)
            return false;

        // Ось сгибания перпендикулярна сегменту; на случай неточности входных
        // данных ортогонализуется, после чего тройка дополняется до правой.
        flexion = unit(flexion - twist * (flexion * twist));
        if (flexion.length2() < 0.5)
            return false;

        // Положительное вращение вокруг оси Z = X × Y переводит X (сегмент) в Y,
        // поэтому знак оси отведения — это знак его проекции на вторую ось качания.
        const double alongLateral = lateral * (twist ^ flexion);
        const double alongFlexion = lateral * flexion;
        if (std::abs(alongLateral) < std::abs(alongFlexion))
            return false;

        frame.twistAxis = twist;
        frame.flexionAxis = flexion;
        frame.lateralAxis = twist ^ flexion;
        frame.lateralSign = alongLateral >= 0.0 ? 1 : -1;
        return true;
    }

    osg::Quatd PoseConverter::bodyOrientation(BodyFrame frame, const osg::Vec3d& segmentDirection,
                                              const osg::Vec3d& forward, const osg::Vec3d& up)
    {
        if (frame == BodyFrame::BindWorld)
        {
            // X --- вперёд, Y --- вверх, Z = X x Y --- вправо.
            const osg::Vec3d x = unit(forward);
            const osg::Vec3d z = unit(x ^ unit(up));
            if (!osg::isFinite(x) || !osg::isFinite(z) || x.length2() < 0.5 || z.length2() < 0.5)
                return osg::Quatd();
            return rotationFromAxes(x, z ^ x, z);
        }

        // segment: Y --- вдоль сегмента, Z --- ось сгибания, X = Y x Z.
        const AnatomicalAxes axes = jointAxes(segmentDirection, forward, up);
        if (axes.segment.length2() < 0.5 || axes.flexion.length2() < 0.5) return osg::Quatd();
        return rotationFromAxes(axes.segment ^ axes.flexion, axes.segment, axes.flexion);
    }

    osg::Quatd PoseConverter::boneToBody(BodyFrame frame, const osg::Quatd& boneWorldOrientation,
                                         const osg::Vec3d& segmentDirection,
                                         const osg::Vec3d& forward, const osg::Vec3d& up)
    {
        // q_bone_to_body = q_world_bone * inverse(q_world_body).
        return unit(unit(boneWorldOrientation) * unit(bodyOrientation(frame, segmentDirection,
                                                                     forward, up)).conj());
    }

    osg::Vec3d PoseConverter::linearVelocity(const osg::Vec3d& centerBefore,
                                             const osg::Vec3d& centerNow, double deltaTime)
    {
        if (!(deltaTime > 0.0) || !std::isfinite(deltaTime)) return osg::Vec3d();
        return (centerNow - centerBefore) / deltaTime;
    }

    osg::Vec3d PoseConverter::angularVelocity(const osg::Quatd& before, const osg::Quatd& now,
                                              double deltaTime)
    {
        if (!(deltaTime > 0.0) || !std::isfinite(deltaTime)) return osg::Vec3d();

        // Относительный поворот в мировых осях: q_now = q_rel * q_before.
        const osg::Quatd relative = unit(unit(before).conj() * unit(now));

        double angle = 0.0;
        osg::Vec3d axis;
        relative.getRotate(angle, axis);
        if (!(angle > 0.0)) return osg::Vec3d();

        // Кратчайший поворот: 270 градусов вокруг оси --- это -90 градусов вокруг той же оси.
        if (angle > std::numbers::pi) angle -= 2.0 * std::numbers::pi;
        return axis * (angle / deltaTime);
    }

    BodyTransform PoseConverter::boneFromBody(const BodyTransform& body, const osg::Quatd& boneToBody)
    {
        // q_world_bone = q_bone_to_body * q_world_body; начало рамки тела --- сустав кости.
        BodyTransform bone;
        bone.position = body.position;
        bone.orientation = unit(unit(boneToBody) * unit(body.orientation));
        return bone;
    }

    osg::Quatd PoseConverter::rootOrientation(const osg::Quatd& pelvisWorldOrientation,
                                              const osg::Quatd& pelvisBindOrientation)
    {
        // q_RootNode = inverse(q_bind_pelvis) * q_world_pelvis.
        return unit(unit(pelvisBindOrientation).conj() * unit(pelvisWorldOrientation));
    }

    BodyTransform PoseConverter::interpolate(const BodyTransform& previous,
                                             const BodyTransform& current, double alpha)
    {
        const double t = std::isfinite(alpha) ? std::clamp(alpha, 0.0, 1.0) : 0.0;

        BodyTransform result;
        result.position = previous.position + (current.position - previous.position) * t;
        result.orientation.slerp(t, unit(previous.orientation), unit(current.orientation));
        result.orientation = unit(result.orientation);
        return result;
    }
} // namespace ragdoll
