#pragma once

// PoseConverter — преобразования между позой Skeleton и физическим состоянием
// (спецификация § 10): рамки тел, анатомические оси суставов, скорости по отсчётам
// позы, запись через корневую кость и интерполяция для отображения.
//
// Математика ведётся в osgMath (двойная точность): v * M, трансляция в последней
// строке, произведение a * b — «сначала a, потом b».

#include <osg/Matrixd>
#include <osg/Quatd>
#include <osg/Vec3d>

#include "ragdollProfile.h"
#include "ragdollTypes.h"

namespace ragdoll
{
    // Анатомические оси сегмента в bind pose (§ 10.7): s — вдоль сегмента к
    // дистальному суставу, flexion — ось сгибания (s x f), lateral — ось отведения
    // (s x l); f — «вперёд» персонажа, l = up x f — «влево».
    struct AnatomicalAxes
    {
        osg::Vec3d segment;
        osg::Vec3d flexion;
        osg::Vec3d lateral;
    };

    class PoseConverter
    {
    public:
        PoseConverter() = delete;

        // Оси сустава по направлению дочернего сегмента и осям персонажа (§ 10.7).
        // Для шарнира ось строится по направлению родительского сегмента.
        static AnatomicalAxes jointAxes(const osg::Vec3d& segmentDirection,
                                        const osg::Vec3d& forward, const osg::Vec3d& up);

        // Рамка тела относительно управляющей кости (§ 10.4): T_bone_body.
        static osg::Matrixd boneToBody(BodyFrame frame, const osg::Vec3d& segmentDirection,
                                       const osg::Vec3d& forward, const osg::Vec3d& up);

        // Скорости по двум отсчётам позы (§ 10.2).
        // Линейная — конечная разность положений центра масс.
        static osg::Vec3d linearVelocity(const osg::Vec3d& centerBefore, const osg::Vec3d& centerNow,
                                         double deltaTime);
        // Угловая — ось и угол поворота, переводящего прежнюю ориентацию в текущую.
        static osg::Vec3d angularVelocity(const osg::Quatd& before, const osg::Quatd& now,
                                          double deltaTime);

        // Мировое преобразование управляющей кости по преобразованию тела (§ 10.3):
        // T_world_bone = T_world_body * inverse(T_bone_body).
        static BodyTransform boneFromBody(const BodyTransform& body, const osg::Matrixd& boneToBody);

        // Мировая ориентация корневой кости RootNode по мировому повороту таза (§ 10.5).
        static osg::Quatd rootOrientation(const osg::Quatd& pelvisWorldOrientation,
                                          const osg::Quatd& pelvisBindOrientation);

        // Интерполяция для отображения (§ 10.6): положение — линейно, ориентация —
        // сферически; alpha = accumulator / fixedTimestep.
        static BodyTransform interpolate(const BodyTransform& previous,
                                         const BodyTransform& current, double alpha);
    };
} // namespace ragdoll
