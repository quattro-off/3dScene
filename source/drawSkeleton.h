#pragma once

// Визуализация скелета Skeleton средствами OpenGL 3.3 Core (glScene.h).
// Зависимости: glScene.h и skeleton.h.
// Порядок преобразований тот же, что в прямой кинематике (skel::ChainFk):
// смещение кости поворачивается мировой ориентацией родителя.

#include "glScene.h"

#include <algorithm>
#include <cmath>
#include <ed/string.h>

#include "skeleton.h"
#include <osg/mathCompat.h>


namespace skeldraw
{
    struct SkeletonDrawStyle
    {
        // Диаметр цилиндра = длина кости * boneDiameterRatio,
        // но не более maxBoneRadius * 2.
        float boneDiameterRatio = 0.10f;
        float maxBoneRadius = 0.025f;

        // Диаметр сустава как доля длины кости. Значение ограничено сверху 0.25.
        float jointDiameterRatio = 0.25f;
        // Максимальный радиус сферы сустава в мировых единицах.
        float maxJointRadius = 0.03f;


        glscene::Color boneColor = glscene::Blue;
        glscene::Color jointColor = glscene::Red;
        bool drawAxes = true;
    };

    // Единичный кватернион либо тождественный поворот (для нулевого или нечислового).
    inline osg::Quatd NormalizedOrIdentity(osg::Quatd q)
    {
        const double len = q.length();
        if (!std::isfinite(len) || len < 1.0e-12)
            return osg::Quatd();

        normalize(q);
        return q;
    }

    inline osg::Vec3d Rotate(const osg::Quatd& orientation,
                           const osg::Vec3d& vector)
    {
        // Нормализованный кватернион поворачивает вектор без масштабирования,
        // поэтому перед Rotate кватернион пропускается через NormalizedOrIdentity.
        return orientation * vector;
    }

    // Локальные оси в точке: X – красная, Y – зелёная, Z – синяя.
    inline void DrawCoordinateAxesAt(glscene::Renderer& renderer,
                                     const osg::Vec3d& position,
                                     const osg::Quatd& worldOrientation,
                                     float axisLength)
    {
        const osg::Quatd q = NormalizedOrIdentity(worldOrientation);

        const osg::Vec3d x = Rotate(q, osg::Vec3d(axisLength, 0.0, 0.0));
        const osg::Vec3d y = Rotate(q, osg::Vec3d(0.0, axisLength, 0.0));
        const osg::Vec3d z = Rotate(q, osg::Vec3d(0.0, 0.0, axisLength));

        renderer.DrawLine(position, position + x, glscene::Red);
        renderer.DrawLine(position, position + y, glscene::Green);
        renderer.DrawLine(position, position + z, glscene::Blue);
    }

    // Радиус сферы сустава по длине кости; 0, если кость или стиль некорректны.
    inline float JointRadiusForBone(const skel::Bone& bone,
                                    const SkeletonDrawStyle& style)
    {
        const double boneLength = bone.get_length().length();
        if (!std::isfinite(boneLength) || boneLength <= 1.0e-8 ||
            !std::isfinite(style.jointDiameterRatio) ||
            !std::isfinite(style.maxJointRadius) ||
            style.jointDiameterRatio <= 0.0f ||
            style.maxJointRadius <= 0.0f)
        {
            return 0.0f;
        }

        // Коэффициент не может превышать 0.25, радиус — maxJointRadius.
        const float ratio = std::min(style.jointDiameterRatio, 0.25f);
        const float radius = static_cast<float>(boneLength) * ratio * 0.5f;
        return std::min(radius, style.maxJointRadius);
    }

    // Кость с суставом на её конце, локальными осями и дочерними костями.
    inline void DrawBoneRecursive(glscene::Renderer& renderer,
                                  const skel::Bone& bone,
                                  const osg::Vec3d& startPosition,
                                  const osg::Quatd& parentWorldOrientation,
                                  const SkeletonDrawStyle& style)
    {
        const osg::Quatd parentQ =
            NormalizedOrIdentity(parentWorldOrientation);

        // Смещение кости поворачивается мировой ориентацией родителя.
        const osg::Vec3d endPosition =
            startPosition + Rotate(parentQ, bone.get_length());

        const double boneLength = (endPosition - startPosition).length();
        if (std::isfinite(boneLength) && boneLength > 1.0e-8 &&
            std::isfinite(style.boneDiameterRatio) &&
            std::isfinite(style.maxBoneRadius) &&
            style.boneDiameterRatio > 0.0f && style.maxBoneRadius > 0.0f)
        {
            // Радиус пропорционален длине кости, но не больше maxBoneRadius.
            const float boneRadius = std::min(
                static_cast<float>(boneLength) * style.boneDiameterRatio * 0.5f,
                style.maxBoneRadius);
            renderer.DrawCylinder(startPosition, endPosition, boneRadius,
                                  style.boneColor);
        }

        const float jointRadius = JointRadiusForBone(bone, style);
        if (jointRadius > 0.0f)
            renderer.DrawSphere(endPosition, jointRadius, style.jointColor);

        // Ориентация кости задана относительно родительской кости.
        // В osgMath произведение a * b означает «сначала a, потом b»:
        // мировая ориентация = bone.get_orientation() * parentQ.
        const osg::Quatd worldOrientation =
            NormalizedOrIdentity(bone.get_orientation() * parentQ);

        if (style.drawAxes)
            DrawCoordinateAxesAt(renderer, endPosition, worldOrientation, jointRadius*2);

        for (const auto& child : bone.get_child())
        {
            DrawBoneRecursive(renderer, child, endPosition, worldOrientation, style);
        }
    }

    // Локальные оси кости и всех дочерних костей.
    inline void DrawAxesRecursive(glscene::Renderer& renderer,
                                  const skel::Bone& bone,
                                  const osg::Vec3d& startPosition,
                                  const osg::Quatd& parentWorldOrientation,
                                  float axisLength)
    {
        const osg::Quatd parentQ =
            NormalizedOrIdentity(parentWorldOrientation);

        const osg::Vec3d endPosition =
            startPosition + Rotate(parentQ, bone.get_length());

        const osg::Quatd worldOrientation =
            NormalizedOrIdentity(bone.get_orientation() * parentQ);

        DrawCoordinateAxesAt(renderer, endPosition, worldOrientation, axisLength);

        for (const auto& child : bone.get_child())
        {
            DrawAxesRecursive(renderer, child, endPosition, worldOrientation, axisLength);
        }
    }

    // Подписи кости и всех дочерних костей (в экранных координатах).
    inline void DrawNamesRecursive(glscene::Renderer& renderer,
                                   const skel::Bone& bone,
                                   const osg::Vec3d& startPosition,
                                   const osg::Quatd& parentWorldOrientation,
                                   const glscene::Color& color)
    {
        const osg::Quatd parentQ =
            NormalizedOrIdentity(parentWorldOrientation);

        const osg::Vec3d endPosition =
            startPosition + Rotate(parentQ, bone.get_length());

        const osg::Quatd worldOrientation =
            NormalizedOrIdentity(bone.get_orientation() * parentQ);

        const ed::string& label = bone.get_id();
        if (!label.empty())
            renderer.DrawLabel(endPosition, label.c_str(), color);

        for (const auto& child : bone.get_child())
        {
            DrawNamesRecursive(renderer, child, endPosition, worldOrientation, color);
        }
    }
} // namespace skeldraw


// Рисует кости и суставы (по умолчанию и локальные оси; подписи — отдельно,
// DrawBoneNames). Вызывать внутри кадра glscene::Renderer.
inline void DrawSkeleton(glscene::Renderer& renderer,
                         const skel::Skeleton& sk,
                         const skeldraw::SkeletonDrawStyle& style = {})
{
    if (sk.bones.empty())
        return;

    const osg::Vec3d rootPosition = sk.world_root_position;

    const float rootJointRadius =
        skeldraw::JointRadiusForBone(sk.skeleton, style);
    if (rootJointRadius > 0.0f)
        renderer.DrawSphere(rootPosition, rootJointRadius, style.jointColor);

    skeldraw::DrawBoneRecursive(renderer, sk.skeleton, rootPosition,
                              osg::Quatd(), style);
}


// Отдельное отображение локальных осей всех костей.
inline void DrawCoordinateSystem(glscene::Renderer& renderer,
                                 const skel::Skeleton& sk,
                                 float axisLength = 0.18f)
{
    if (sk.bones.empty() || axisLength <= 0.0f)
        return;

    skeldraw::DrawAxesRecursive(renderer, sk.skeleton, sk.world_root_position,
                              osg::Quatd(), axisLength);
}


// Отдельное отображение подписей костей: SceneApp выводит их поверх сцены.
inline void DrawBoneNames(glscene::Renderer& renderer,
                          const skel::Skeleton& sk,
                          const glscene::Color& color = glscene::DarkGray)
{
    if (sk.bones.empty())
        return;

    skeldraw::DrawNamesRecursive(renderer, sk.skeleton, sk.world_root_position,
                               osg::Quatd(), color);
}
