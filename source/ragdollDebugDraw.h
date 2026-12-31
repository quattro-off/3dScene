#pragma once

// Отладочный рендерер подсистемы Ragdoll (спецификация v1.2 § 17; спецификация
// GUI v1.0 § 9): рисует снимок RagdollManager::collectDebugData() средствами
// glscene::Renderer. Физического кода здесь нет: только примитивы и цвета из
// снимка. Геометрия тел (необязательная, по значению) нужна для формы
// коллайдеров, длин сегментов и центров масс; без неё тело рисуется цилиндром
// радиуса 0.05 м.
//
// Вызывается из drawCallback кадра приложения после скелета.

#include "glScene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "ragdoll/ragdollProfile.h"
#include "ragdoll/ragdollTypes.h"

namespace app
{
    // Флаги визуализации (спецификация GUI v1.0 § 9). Панель копирует свои
    // переключатели сюда каждый кадр.
    struct DebugDrawSettings
    {
        bool showBodies         = true;
        bool showColliders      = true;
        bool showJoints         = false;
        bool showMassCenters    = false;
        bool showContacts       = false;
        bool showContactNormals = false;
    };

    namespace debugdraw
    {
        // Число пи (в проекте нет константы пи в открытых заголовках).
        inline constexpr double kPi = 3.14159265358979323846;

        // Цвета отладочной геометрии.
        inline constexpr glscene::Color kBody{200.0f / 255.0f, 200.0f / 255.0f, 200.0f / 255.0f};
        inline constexpr glscene::Color kCollider{1.0f, 161.0f / 255.0f, 0.0f};
        inline constexpr glscene::Color kJoint{1.0f, 215.0f / 255.0f, 0.0f};
        inline constexpr glscene::Color kAxisX{1.0f, 41.0f / 255.0f, 55.0f / 255.0f};
        inline constexpr glscene::Color kAxisY{0.0f, 158.0f / 255.0f, 47.0f / 255.0f};
        inline constexpr glscene::Color kAxisZ{70.0f / 255.0f, 120.0f / 255.0f, 1.0f};
        inline constexpr glscene::Color kMassCenter{1.0f, 0.0f, 1.0f};
        inline constexpr glscene::Color kContact{1.0f, 41.0f / 255.0f, 55.0f / 255.0f};
        inline constexpr glscene::Color kNormal{0.0f, 1.0f, 1.0f};

        // Единичный вектор либо нулевой вектор (для нулевого или выродившегося).
        inline osg::Vec3d UnitOrZero(osg::Vec3d v)
        {
            const double norm = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (!(norm > 1.0e-12))
                return {};
            return v * (1.0 / norm);
        }

        // Ось, ортогональная заданной: перпендикуляр к наименее связанной
        // с ней координатной оси (как в glscene::DrawCylinder).
        inline osg::Vec3d PerpTo(const osg::Vec3d& axis)
        {
            const osg::Vec3d helper = std::fabs(axis.z()) < 0.9
                                        ? osg::Vec3d(0.0, 0.0, 1.0)
                                        : osg::Vec3d(0.0, 1.0, 0.0);
            return UnitOrZero(axis ^ helper);
        }

        // Круг радиуса r в плоскости, ортогональной оси n, 24 сегмента.
        inline void DrawCircle(glscene::Renderer& renderer, const osg::Vec3d& center,
                               const osg::Vec3d& axis, double radius,
                               const glscene::Color& color)
        {
            const osg::Vec3d n = UnitOrZero(axis);
            const osg::Vec3d u = PerpTo(n);
            const osg::Vec3d v = n ^ u;

            constexpr int kSegments = 24;
            for (int segment = 0; segment < kSegments; ++segment)
            {
                const double theta0 = 2.0 * kPi * segment / kSegments;
                const double theta1 = 2.0 * kPi * (segment + 1) / kSegments;
                const osg::Vec3d a = center + u * (radius * std::cos(theta0))
                                      + v * (radius * std::sin(theta0));
                const osg::Vec3d b = center + u * (radius * std::cos(theta1))
                                      + v * (radius * std::sin(theta1));
                renderer.DrawLine(a, b, color);
            }
        }

        // Капсула проволокой: два круга на концах и четыре образующие.
        inline void DrawCapsuleWire(glscene::Renderer& renderer, const osg::Vec3d& center,
                                    const osg::Quatd& orientation, double halfHeight,
                                    double radius, const glscene::Color& color)
        {
            const osg::Vec3d axis = UnitOrZero(orientation * osg::Vec3d(0.0, 1.0, 0.0));
            const osg::Vec3d first = center + axis * halfHeight;
            const osg::Vec3d second = center - axis * halfHeight;
            DrawCircle(renderer, first, axis, radius, color);
            DrawCircle(renderer, second, axis, radius, color);

            const osg::Vec3d u = PerpTo(axis);
            const osg::Vec3d v = axis ^ u;
            constexpr int kRails = 4;
            for (int rail = 0; rail < kRails; ++rail)
            {
                const double theta = 2.0 * kPi * rail / kRails;
                const osg::Vec3d offset = u * (radius * std::cos(theta))
                                       + v * (radius * std::sin(theta));
                renderer.DrawLine(first + offset, second + offset, color);
            }
        }

        // Бокс проволокой: 8 углов и 12 рёбер.
        inline void DrawBoxWire(glscene::Renderer& renderer, const osg::Vec3d& center,
                                const osg::Quatd& orientation, const osg::Vec3d& halfExtents,
                                const glscene::Color& color)
        {
            const double hx = halfExtents[0];
            const double hy = halfExtents[1];
            const double hz = halfExtents[2];

            osg::Vec3d corners[8];
            for (int index = 0; index < 8; ++index)
            {
                const double sx = (index & 4) != 0 ? hx : -hx;
                const double sy = (index & 2) != 0 ? hy : -hy;
                const double sz = (index & 1) != 0 ? hz : -hz;
                corners[index] = center + orientation * osg::Vec3d(sx, sy, sz);
            }

            for (int index = 0; index < 8; ++index)
            {
                for (int bit = 0; bit < 3; ++bit)
                {
                    const int other = index ^ (1 << bit);
                    if (other > index)
                        renderer.DrawLine(corners[index], corners[other], color);
                }
            }
        }

        // Геометрия тела снимка — то, что отрисовке нужно из BodySettings профиля
        // экземпляра: коллайдер, длина сегмента и центр масс. Хранится по значению:
        // экземпляр удаляется в фазе виджетов (кнопка «Удалить», передача в анимацию,
        // замена скелета) — после того как снимок собран, но до отрисовки кадра, и
        // указатель на профиль экземпляра к этому моменту повиснет.
        struct BodyGeometry
        {
            ragdoll::ColliderSettings collider;
            double                  segmentLength = 0.0;
            osg::Vec3d              centerOfMass;

            // Геометрия по настройкам тела профиля.
            static BodyGeometry     of(const ragdoll::BodySettings& settings)
            {
                return {settings.collider, settings.segmentLength, settings.centerOfMass};
            }
        };

        // Радиус и длина тела для cylиндра: из геометрии тела либо оценка.
        inline void BodyShape(const BodyGeometry& geometry, double& radius,
                              double& length)
        {
            radius = geometry.collider.type == ragdoll::ColliderType::Sphere
                       ? geometry.collider.radius
                       : geometry.collider.type == ragdoll::ColliderType::Capsule
                       ? geometry.collider.radius
                       : std::max(geometry.collider.halfExtents[0],
                                  std::max(geometry.collider.halfExtents[1],
                                           geometry.collider.halfExtents[2]));
            length = geometry.segmentLength > 0.0 ? geometry.segmentLength : 0.3;
            if (!(radius > 0.0))
                radius = 0.05;
        }
    } // namespace debugdraw

    // Отрисовка снимка состояния физической системы. geometry — геометрия каждого
    // тела (параллельно data.bodies, RagdollPanel::bodyGeometry()): формы
    // коллайдеров, длины сегментов и центры масс — копия из профиля экземпляра,
    // которому принадлежит тело (после правки файла он отличается от текущего
    // профиля панели). Тело без геометрии рисуется упрощённо.
    inline void DrawRagdollDebug(glscene::Renderer& renderer,
                                 const ragdoll::RagdollDebugData& data,
                                 const DebugDrawSettings& settings,
                                 const std::vector<std::optional<debugdraw::BodyGeometry>>& geometry)
    {
        // Геометрия тела по индексу снимка; nullptr — тела в массиве нет.
        const auto geometryOf = [&geometry](size_t index) -> const debugdraw::BodyGeometry*
        {
            return index < geometry.size() && geometry[index].has_value()
                 ? &geometry[index].value() : nullptr;
        };

        // Тела: цилиндр от сустава управляющей кости вдоль сегмента.
        if (settings.showBodies)
        {
            for (size_t index = 0; index < data.bodies.size(); ++index)
            {
                const ragdoll::DebugBody& body = data.bodies[index];
                const debugdraw::BodyGeometry* shape = geometryOf(index);

                double radius = 0.05;
                double length = 0.3;
                if (shape != nullptr)
                    debugdraw::BodyShape(*shape, radius, length);

                const osg::Vec3d start = body.transform.position;
                const osg::Vec3d end = start
                                     + body.transform.orientation * osg::Vec3d(0.0, length, 0.0);
                renderer.DrawCylinder(start, end, radius, debugdraw::kBody);
            }
        }

        // Коллайдеры: форма из геометрии тела (сфера, капсула, бокс).
        if (settings.showColliders)
        {
            for (size_t index = 0; index < data.bodies.size(); ++index)
            {
                const ragdoll::DebugBody& body = data.bodies[index];
                const debugdraw::BodyGeometry* shape = geometryOf(index);
                if (shape == nullptr)
                    continue;

                const ragdoll::ColliderSettings& collider = shape->collider;
                const bool capsule = collider.type == ragdoll::ColliderType::Capsule;

                // Центр примитива — как у физического коллайдера (joltPhysicsBackend.cpp,
                // createCollider): капсула центрирована на середине сегмента, и её
                // collider.position нулевой; сфера и бокс — по смещению коллайдера.
                // Проволока, центрированная на суставе, уходила бы на полсегмента
                // к родительскому суставу.
                const osg::Vec3d center = body.transform.position
                                        + body.transform.orientation
                                        * (capsule ? osg::Vec3d(0.0, 0.5 * shape->segmentLength, 0.0)
                                                   : collider.position);

                switch (collider.type)
                {
                case ragdoll::ColliderType::Sphere:
                    renderer.DrawSphereWires(center, collider.radius, 12, 8,
                                             debugdraw::kCollider);
                    break;
                case ragdoll::ColliderType::Capsule:
                    // Полная длина с полусферами — сегмент, как у физической капсулы:
                    // образующие короче сегмента на два радиуса.
                    debugdraw::DrawCapsuleWire(renderer, center, body.transform.orientation,
                                               shape->segmentLength * 0.5 - collider.radius,
                                               collider.radius, debugdraw::kCollider);
                    break;
                case ragdoll::ColliderType::Box:
                    debugdraw::DrawBoxWire(renderer, center, body.transform.orientation,
                                           collider.halfExtents, debugdraw::kCollider);
                    break;
                }
            }
        }

        // Суставы: точка и три оси рамки дочернего тела.
        if (settings.showJoints)
        {
            constexpr double kAxisLength = 0.08;
            for (const ragdoll::BodyTransform& joint : data.joints)
            {
                renderer.DrawSphere(joint.position, 0.02, debugdraw::kJoint);
                const osg::Vec3d xAxis = joint.orientation * osg::Vec3d(1.0, 0.0, 0.0);
                const osg::Vec3d yAxis = joint.orientation * osg::Vec3d(0.0, 1.0, 0.0);
                const osg::Vec3d zAxis = joint.orientation * osg::Vec3d(0.0, 0.0, 1.0);
                renderer.DrawLine(joint.position, joint.position + xAxis * kAxisLength,
                                  debugdraw::kAxisX);
                renderer.DrawLine(joint.position, joint.position + yAxis * kAxisLength,
                                  debugdraw::kAxisY);
                renderer.DrawLine(joint.position, joint.position + zAxis * kAxisLength,
                                  debugdraw::kAxisZ);
            }
        }

        // Центры масс: точка в мировой координате рамки тела.
        if (settings.showMassCenters)
        {
            for (size_t index = 0; index < data.bodies.size(); ++index)
            {
                const ragdoll::DebugBody& body = data.bodies[index];
                const debugdraw::BodyGeometry* shape = geometryOf(index);
                if (shape == nullptr)
                    continue;

                const osg::Vec3d center = body.transform.position
                                        + body.transform.orientation * shape->centerOfMass;
                renderer.DrawSphere(center, 0.015, debugdraw::kMassCenter);
            }
        }

        // Контакты и нормали.
        if (settings.showContacts)
        {
            for (const osg::Vec3d& point : data.contactPoints)
                renderer.DrawSphere(point, 0.012, debugdraw::kContact);
        }
        if (settings.showContactNormals)
        {
            for (size_t index = 0; index < data.contactPoints.size(); ++index)
            {
                if (index >= data.contactNormals.size())
                    break;
                const osg::Vec3d normal = debugdraw::UnitOrZero(data.contactNormals[index]);
                if (!(normal.length() > 1.0e-12))
                    continue;
                renderer.DrawLine(data.contactPoints[index],
                                  data.contactPoints[index] + normal * 0.1,
                                  debugdraw::kNormal);
            }
        }
    }
} // namespace app