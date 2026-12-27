#pragma once

// PoseConverter — преобразования между позой Skeleton и физическим состоянием
// (спецификация § 10): рамки тел, анатомические оси суставов, скорости по отсчётам
// позы, запись через корневую кость и интерполяция для отображения.
//
// Математика ведётся в osgMath (двойная точность): v * M, трансляция в последней
// строке, произведение a * b — «сначала a, потом b». Формулы спецификации записаны
// в абстрактных (столбцовых) обозначениях; здесь порядок сомножителей приведён
// к соглашениям osgMath (§ 2.2).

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

    // Ортонормированная рамка сустава sixDof (спецификация § 12.3) в осях bind pose:
    // twistAxis — ось скручивания (вдоль сегмента), flexionAxis — ось сгибания,
    // lateralAxis = twistAxis × flexionAxis — вторая ось качания. Ось отведения
    // анатомических осей в общем случае не перпендикулярна оси сгибания, поэтому
    // положительному отведению соответствует ось lateralAxis, взятая с знаком
    // lateralSign (+1 или −1).
    struct JointFrame
    {
        osg::Vec3d twistAxis;
        osg::Vec3d flexionAxis;
        osg::Vec3d lateralAxis;
        int lateralSign = 1;
    };

    class PoseConverter
    {
    public:
        PoseConverter() = delete;

        // Рамка сустава sixDof по анатомическим осям (§ 10.7, § 12.3). Оси должны
        // быть определены (загрузчик профиля это проверяет). false — ось отведения
        // ближе к оси сгибания, чем к lateralAxis (сегмент близок к горизонтали и
        // диагонален к осям персонажа): предел отведения нельзя задать на отдельной
        // оси качания, frame не меняется.
        static bool jointFrame(const AnatomicalAxes& axes, JointFrame& frame);

        // Оси сустава по направлению дочернего сегмента и осям персонажа (§ 10.7).
        // Все векторы единичные. Если сегмент параллелен forward, ось сгибания
        // строится по up; для вырожденного направления (нулевой сегмент, либо
        // up параллелен forward) соответствующая ось — нулевой вектор.
        static AnatomicalAxes jointAxes(const osg::Vec3d& segmentDirection,
                                        const osg::Vec3d& forward, const osg::Vec3d& up);

        // Ось шарнира (§ 10.7): по направлению родительского сегмента; bend="forward" —
        // s_p x f (при положительном угле дистальный конец дочернего сегмента уходит
        // вперёд), bend="backward" — f x s_p. Нулевой вектор — направление вырождено.
        static osg::Vec3d hingeAxis(const osg::Vec3d& parentSegmentDirection,
                                    const osg::Vec3d& forward, HingeBend bend);

        // Ориентация рамки тела в мировых осях bind pose: для segment — Y вдоль
        // сегмента, Z — ось сгибания, X = Y x Z; для bindWorld — X вперёд, Y вверх,
        // Z вправо. Единичный кватернион; тождественный поворот для вырожденных осей.
        static osg::Quatd bodyOrientation(BodyFrame frame, const osg::Vec3d& segmentDirection,
                                          const osg::Vec3d& forward, const osg::Vec3d& up);

        // Рамка тела относительно управляющей кости (§ 10.4): поворот T_bone_body,
        // переводящий координаты вектора из рамки кости в рамку тела
        // (v_body = boneToBody * v_bone). В записи osgMath:
        // q_world_body = inverse(boneToBody) * q_world_bone.
        static osg::Quatd boneToBody(BodyFrame frame, const osg::Quatd& boneWorldOrientation,
                                     const osg::Vec3d& segmentDirection,
                                     const osg::Vec3d& forward, const osg::Vec3d& up);

        // Скорости по двум отсчётам позы (§ 10.2).
        // Линейная — конечная разность положений центра масс.
        static osg::Vec3d linearVelocity(const osg::Vec3d& centerBefore, const osg::Vec3d& centerNow,
                                         double deltaTime);
        // Угловая — ось и угол поворота, переводящего прежнюю ориентацию в текущую.
        // Угол берётся кратчайшим (до 180°); ориентации предполагаются единичными.
        static osg::Vec3d angularVelocity(const osg::Quatd& before, const osg::Quatd& now,
                                          double deltaTime);

        // Мировое преобразование управляющей кости по преобразованию тела (§ 10.3).
        // В записи osgMath: q_world_bone = boneToBody * q_world_body.
        static BodyTransform boneFromBody(const BodyTransform& body, const osg::Quatd& boneToBody);

        // Ориентация корневой кости RootNode по мировому повороту таза (§ 10.5):
        // q_RootNode = inverse(q_bind_pelvis) * q_world_pelvis.
        static osg::Quatd rootOrientation(const osg::Quatd& pelvisWorldOrientation,
                                          const osg::Quatd& pelvisBindOrientation);

        // Интерполяция для отображения (§ 10.6): положение — линейно, ориентация —
        // сферически; alpha = accumulator / fixedTimestep, ограничивается отрезком [0, 1].
        static BodyTransform interpolate(const BodyTransform& previous,
                                         const BodyTransform& current, double alpha);
    };
} // namespace ragdoll
