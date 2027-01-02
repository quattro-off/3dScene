#include "worldViewport.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include <osg/mathCompat.h>

namespace app::worlddraw
{
    namespace
    {
        constexpr double kDegToRad = std::numbers::pi / 180.0;
        constexpr double kEpsilon = 1e-12;

        // Вектор, повёрнутый кватернионом (через матрицу поворота osgMath).
        osg::Vec3d rotated(const osg::Quatd& rotation, const osg::Vec3d& vector)
        {
            return vector * osg::Matrixd(rotation);
        }

        // Расстояние от точки до отрезка на экране (пиксели).
        float distanceToSegment(const osg::Vec2d& point, const osg::Vec2d& from, const osg::Vec2d& to)
        {
            const osg::Vec2d span = to - from;
            const double length2 = span * span;
            if (length2 < kEpsilon)
                return static_cast<float>((point - from).length());
            const double t = std::clamp((point - from) * span / length2, 0.0, 1.0);
            return static_cast<float>((point - (from + span * t)).length());
        }

        // Базис в плоскости, перпендикулярной оси.
        void perpendicularBasis(const osg::Vec3d& axis, osg::Vec3d& u, osg::Vec3d& v)
        {
            const osg::Vec3d helper = std::abs(axis.z) < 0.9 ? osg::Vec3d(0.0, 0.0, 1.0)
                                                             : osg::Vec3d(0.0, 1.0, 0.0);
            u = (helper ^ axis);
            u.normalize();
            v = axis ^ u;
        }

        const glscene::Color kCharacterColor{0.20f, 0.72f, 0.70f};
        const glscene::Color kDeadColor{0.55f, 0.20f, 0.20f};
        const glscene::Color kPhysicalColor{0.85f, 0.55f, 0.25f};
        const glscene::Color kStaticColor{0.70f, 0.70f, 0.72f};
        const glscene::Color kStructuralColor{0.55f, 0.62f, 0.75f};

        // Оси gizmo — красная X, зелёная Y, синяя Z; ось под мышью — жёлтая.
        glscene::Color axisColor(GizmoAxis axis, GizmoAxis hovered)
        {
            if (axis == hovered)
                return glscene::Yellow;
            switch (axis)
            {
            case GizmoAxis::X: return glscene::Red;
            case GizmoAxis::Y: return glscene::Green;
            case GizmoAxis::Z: return glscene::Blue;
            case GizmoAxis::None: break;
            }
            return glscene::DarkGray;
        }

        constexpr float kGizmoLineWidth = 3.0f;

        // Оси рамки (единичные): образы локальных X, Y, Z — столбцы блока поворота
        // в записи с векторами-строками.
        osg::Vec3d frameAxis(const osg::Matrixd& frame, int column)
        {
            return osg::Vec3d(frame(0, column), frame(1, column), frame(2, column));
        }

        void drawBoxWire(glscene::Renderer& renderer, const osg::Matrixd& frame, const osg::Vec3d& half,
                         const glscene::Color& color)
        {
            const osg::Vec3d x = frameAxis(frame, 0), y = frameAxis(frame, 1), z = frameAxis(frame, 2);
            const osg::Vec3d& origin = frame.getTrans();
            const osg::Vec3d hx = x * half.x, hy = y * half.y, hz = z * half.z;
            for (int sx = -1; sx <= 1; sx += 2)
            {
                for (int sy = -1; sy <= 1; sy += 2)
                {
                    const osg::Vec3d a = origin + hx * sx + hy * sy;
                    renderer.DrawLine(a - hz, a + hz, color);
                }
                for (int sz = -1; sz <= 1; sz += 2)
                {
                    const osg::Vec3d a = origin + hx * sx + hz * sz;
                    renderer.DrawLine(a - hy, a + hy, color);
                }
            }
            for (int sy = -1; sy <= 1; sy += 2)
            {
                for (int sz = -1; sz <= 1; sz += 2)
                {
                    const osg::Vec3d a = origin + hy * sy + hz * sz;
                    renderer.DrawLine(a - hx, a + hx, color);
                }
            }
        }
    }

    // --- Лучи и проекция -----------------------------------------------------------------

    Ray screenRay(const ViewFrame& view, float x, float y)
    {
        const double tanHalf = std::tan(view.fovy * kDegToRad * 0.5);
        const double aspect = view.height > 0.0f ? static_cast<double>(view.width) / view.height : 1.0;
        const double ndcX = (2.0 * x / view.width - 1.0) * tanHalf * aspect;
        const double ndcY = (1.0 - 2.0 * y / view.height) * tanHalf;

        Ray ray;
        ray.origin = view.eye();
        ray.direction = view.forward() + view.right() * ndcX + view.up() * ndcY;
        ray.direction.normalize();
        return ray;
    }

    bool projectPoint(const ViewFrame& view, const osg::Vec3d& point, float& x, float& y)
    {
        const osg::Vec3d relative = point - view.eye();
        const double depth = relative * view.forward();
        if (!(depth > kEpsilon))
            return false;

        const double tanHalf = std::tan(view.fovy * kDegToRad * 0.5);
        const double aspect = view.height > 0.0f ? static_cast<double>(view.width) / view.height : 1.0;
        x = static_cast<float>(((relative * view.right()) / (depth * tanHalf * aspect) + 1.0) * 0.5 * view.width);
        y = static_cast<float>((1.0 - (relative * view.up()) / (depth * tanHalf)) * 0.5 * view.height);
        return true;
    }

    float pixelsPerUnit(const ViewFrame& view, const osg::Vec3d& world)
    {
        const double depth = (world - view.eye()) * view.forward();
        if (!(depth > kEpsilon))
            return 0.0f;
        const double tanHalf = std::tan(view.fovy * kDegToRad * 0.5);
        return static_cast<float>(view.height / (2.0 * depth * tanHalf));
    }

    // --- Пересечения -------------------------------------------------------------------------

    std::optional<double> intersectSphere(const Ray& ray, const osg::Vec3d& center, double radius)
    {
        if (!(radius > 0.0))
            return std::nullopt;

        const osg::Vec3d offset = ray.origin - center;
        const double half = offset * ray.direction;
        const double c = offset * offset - radius * radius;
        if (c <= 0.0)
            return std::nullopt;                 // начало луча внутри сферы

        const double discriminant = half * half - c;
        if (discriminant < 0.0)
            return std::nullopt;
        const double t = -half - std::sqrt(discriminant);
        if (t < 0.0)
            return std::nullopt;
        return t;
    }

    std::optional<double> intersectBox(const Ray& ray, const osg::Matrixd& frame, const osg::Vec3d& halfSize)
    {
        // Луч в осях рамки: точки — вектор-строки, world * frame = local.
        const osg::Matrixd inverse = osg::Matrixd::inverse(frame);
        const osg::Vec3d origin = ray.origin * inverse;
        osg::Vec3d direction = (ray.origin + ray.direction) * inverse - origin;
        const double length = direction.length();
        if (!(length > kEpsilon))
            return std::nullopt;
        direction /= length;

        const double components[3] = {direction.x, direction.y, direction.z};
        const double starts[3] = {origin.x, origin.y, origin.z};
        const double halves[3] = {halfSize.x, halfSize.y, halfSize.z};

        double tMin = 0.0;
        double tMax = std::numeric_limits<double>::infinity();
        for (int axis = 0; axis < 3; ++axis)
        {
            if (std::abs(components[axis]) < kEpsilon)
            {
                if (std::abs(starts[axis]) > halves[axis])
                    return std::nullopt;
                continue;
            }
            double t1 = (-halves[axis] - starts[axis]) / components[axis];
            double t2 = (halves[axis] - starts[axis]) / components[axis];
            if (t1 > t2)
                std::swap(t1, t2);
            tMin = std::max(tMin, t1);
            tMax = std::min(tMax, t2);
            if (tMin > tMax)
                return std::nullopt;
        }
        if (!(tMin > 0.0))
            return std::nullopt;                 // начало внутри или коробка за камерой
        return tMin / length;
    }

    std::optional<double> intersectCapsule(const Ray& ray, const osg::Vec3d& from, const osg::Vec3d& to,
                                           double radius)
    {
        if (!(radius > 0.0))
            return std::nullopt;

        osg::Vec3d along = to - from;
        const double length = along.length();
        if (!(length > kEpsilon))
            return intersectSphere(ray, from, radius);
        along /= length;

        // Ближайшие точки луча P(t) = O + t·u и оси Q(s) = A + s·v, s в [0, length].
        const osg::Vec3d w = ray.origin - from;
        const double b = ray.direction * along;
        const double d = w * ray.direction;
        const double e = w * along;
        const double denominator = 1.0 - b * b;

        double s = 0.0;
        double t = 0.0;
        if (denominator < 1e-9)
        {
            // Луч параллелен оси: достаточно сферы в ближайшей к началу луча точке оси.
            s = std::clamp(-e, 0.0, length);
            return intersectSphere(ray, from + along * s, radius);
        }
        t = (b * e - d) / denominator;
        s = std::clamp(t * b + e, 0.0, length);
        t = s * b - d;

        const osg::Vec3d onRay = ray.origin + ray.direction * t;
        const osg::Vec3d onAxis = from + along * s;
        const double distance2 = (onRay - onAxis).length2();
        if (distance2 > radius * radius)
            return std::nullopt;
        const double hit = t - std::sqrt(radius * radius - distance2);
        if (hit < 0.0)
            return std::nullopt;
        return hit;
    }

    // --- Прокси -----------------------------------------------------------------------------

    std::vector<ProxyShape> objectProxies(const wos::WorldObject& object)
    {
        std::vector<ProxyShape> proxies;
        const wos::Transform& transform = object.transform();
        const osg::Vec3d& scale = transform.scale;
        const double uniform = std::min({scale.x, scale.y, scale.z});
        const osg::Vec3d position = transform.position;

        const auto appendShape = [&](const wos::CollisionShape& shape)
        {
            ProxyShape proxy;
            // Рамка фигуры: ориентация фигуры в осях объекта, затем ориентация объекта;
            // смещение масштабируется по осям объекта.
            proxy.frame.makeRotate(shape.rotation * transform.rotation);
            const osg::Vec3d scaledOffset(shape.offset.x * scale.x, shape.offset.y * scale.y,
                                          shape.offset.z * scale.z);
            proxy.frame.setTrans(position + rotated(transform.rotation, scaledOffset));
            switch (shape.type)
            {
            case wos::CollisionShapeType::Box:
                proxy.kind = ProxyShape::Kind::Box;
                proxy.halfExtents = osg::Vec3d(shape.halfExtents.x * scale.x, shape.halfExtents.y * scale.y,
                                               shape.halfExtents.z * scale.z);
                break;
            case wos::CollisionShapeType::Sphere:
                proxy.kind = ProxyShape::Kind::Sphere;
                proxy.radius = shape.radius * uniform;
                break;
            case wos::CollisionShapeType::Capsule:
                proxy.kind = ProxyShape::Kind::Capsule;
                proxy.radius = shape.radius * std::min(scale.x, scale.z);
                proxy.halfHeight = std::max(0.0, shape.halfHeight * scale.y);
                break;
            }
            proxies.push_back(proxy);
        };

        switch (object.category())
        {
        case wos::ObjectCategory::Character:
        {
            // Капсула ростом человека от точки стояния: рамка — центр капсулы.
            ProxyShape proxy;
            proxy.kind = ProxyShape::Kind::Capsule;
            proxy.frame.makeRotate(transform.rotation);
            const double height = kCharacterHeight * scale.y;
            proxy.radius = std::min(kCharacterRadius * std::min(scale.x, scale.z), height * 0.5);
            proxy.halfHeight = std::max(0.0, height * 0.5 - proxy.radius);
            const osg::Vec3d up = rotated(transform.rotation, osg::Vec3d(0.0, 1.0, 0.0));
            proxy.frame.setTrans(position + up * (height * 0.5));
            proxies.push_back(proxy);
            break;
        }
        case wos::ObjectCategory::PhysicalAsset:
            appendShape(static_cast<const wos::PhysicalAsset&>(object).collision);
            break;
        case wos::ObjectCategory::StaticAsset:
            for (const wos::CollisionShape& shape : static_cast<const wos::StaticAsset&>(object).collisions.shapes)
                appendShape(shape);
            break;
        case wos::ObjectCategory::StructuralAsset:
            for (const wos::CollisionShape& shape : static_cast<const wos::StructuralAsset&>(object).collisions.shapes)
                appendShape(shape);
            break;
        }
        return proxies;
    }

    std::optional<double> intersectProxy(const Ray& ray, const ProxyShape& proxy)
    {
        switch (proxy.kind)
        {
        case ProxyShape::Kind::Box:
            return intersectBox(ray, proxy.frame, proxy.halfExtents);
        case ProxyShape::Kind::Sphere:
            return intersectSphere(ray, proxy.frame.getTrans(), proxy.radius);
        case ProxyShape::Kind::Capsule:
        {
            const osg::Vec3d axis = frameAxis(proxy.frame, 1);
            const osg::Vec3d half = axis * proxy.halfHeight;
            const osg::Vec3d center = proxy.frame.getTrans();
            return intersectCapsule(ray, center - half, center + half, proxy.radius);
        }
        }
        return std::nullopt;
    }

    wos::ObjectID pickObject(const Ray& ray, const wos::World& world)
    {
        std::vector<wos::WorldObject*> objects;
        world.enumerate(objects);

        wos::ObjectID best = wos::ObjectID::invalid();
        double bestDistance = std::numeric_limits<double>::infinity();
        for (const wos::WorldObject* object : objects)
        {
            for (const ProxyShape& proxy : objectProxies(*object))
            {
                const std::optional<double> hit = intersectProxy(ray, proxy);
                if (hit.has_value() && *hit < bestDistance)
                {
                    bestDistance = *hit;
                    best = object->id();
                }
            }
        }
        return best;
    }

    // --- Gizmo -------------------------------------------------------------------------------

    osg::Vec3d gizmoAxisVector(GizmoAxis axis)
    {
        switch (axis)
        {
        case GizmoAxis::X: return osg::Vec3d(1.0, 0.0, 0.0);
        case GizmoAxis::Y: return osg::Vec3d(0.0, 1.0, 0.0);
        case GizmoAxis::Z: return osg::Vec3d(0.0, 0.0, 1.0);
        case GizmoAxis::None: break;
        }
        return osg::Vec3d(0.0, 0.0, 0.0);
    }

    double gizmoLength(const ViewFrame& view, const osg::Vec3d& origin)
    {
        // Рукоять занимает kGizmoScreenFraction высоты кадра.
        const float pixels = pixelsPerUnit(view, origin);
        if (!(pixels > 0.0f))
            return 1.0;
        return kGizmoScreenFraction * view.height / pixels;
    }

    GizmoHit hitGizmoHandles(const ViewFrame& view, const osg::Vec3d& origin, double length,
                             float x, float y, float tolerancePx)
    {
        GizmoHit best;
        best.distance = tolerancePx;
        const osg::Vec2d point(x, y);
        float originX = 0.0f, originY = 0.0f;
        if (!projectPoint(view, origin, originX, originY))
            return best;

        for (const GizmoAxis axis : {GizmoAxis::X, GizmoAxis::Y, GizmoAxis::Z})
        {
            float tipX = 0.0f, tipY = 0.0f;
            if (!projectPoint(view, origin + gizmoAxisVector(axis) * length, tipX, tipY))
                continue;
            const float distance = distanceToSegment(point, osg::Vec2d(originX, originY), osg::Vec2d(tipX, tipY));
            if (distance < best.distance)
                best = GizmoHit{axis, distance};
        }
        return best;
    }

    GizmoHit hitGizmoRings(const ViewFrame& view, const osg::Vec3d& origin, double length,
                           float x, float y, float tolerancePx)
    {
        GizmoHit best;
        best.distance = tolerancePx;
        const osg::Vec2d point(x, y);
        constexpr int kSegments = 48;

        for (const GizmoAxis axis : {GizmoAxis::X, GizmoAxis::Y, GizmoAxis::Z})
        {
            osg::Vec3d u, v;
            perpendicularBasis(gizmoAxisVector(axis), u, v);

            bool previousValid = false;
            osg::Vec2d previous;
            for (int index = 0; index <= kSegments; ++index)
            {
                const double angle = 2.0 * std::numbers::pi * index / kSegments;
                const osg::Vec3d world = origin + (u * std::cos(angle) + v * std::sin(angle)) * length;
                float screenX = 0.0f, screenY = 0.0f;
                const bool valid = projectPoint(view, world, screenX, screenY);
                if (valid && previousValid)
                {
                    const float distance = distanceToSegment(point, previous, osg::Vec2d(screenX, screenY));
                    if (distance < best.distance)
                        best = GizmoHit{axis, distance};
                }
                previous = osg::Vec2d(screenX, screenY);
                previousValid = valid;
            }
        }
        return best;
    }

    double axisTranslation(const ViewFrame& view, const osg::Vec3d& origin, GizmoAxis axis, double dx, double dy)
    {
        float originX = 0.0f, originY = 0.0f, tipX = 0.0f, tipY = 0.0f;
        if (!projectPoint(view, origin, originX, originY)
            || !projectPoint(view, origin + gizmoAxisVector(axis), tipX, tipY))
            return 0.0;
        const osg::Vec2d screen(tipX - originX, tipY - originY);
        const double length2 = screen * screen;
        if (length2 < kEpsilon)
            return 0.0;
        return (osg::Vec2d(dx, dy) * screen) / length2;
    }

    double axisScaleDelta(const ViewFrame& view, const osg::Vec3d& origin, GizmoAxis axis, double dx, double dy)
    {
        return axisTranslation(view, origin, axis, dx, dy);
    }

    double ringRotation(const ViewFrame& view, const osg::Vec3d& origin, GizmoAxis axis,
                        const osg::Vec2d& startPx, const osg::Vec2d& nowPx)
    {
        float centerX = 0.0f, centerY = 0.0f;
        if (!projectPoint(view, origin, centerX, centerY))
            return 0.0;
        const osg::Vec2d center(centerX, centerY);
        const osg::Vec2d from = startPx - center;
        const osg::Vec2d to = nowPx - center;
        if (from.length2() < kEpsilon || to.length2() < kEpsilon)
            return 0.0;

        // Экранная ось Y направлена вниз: положительное векторное произведение здесь —
        // поворот по часовой стрелке на экране.
        const double cross = from.x * to.y - from.y * to.x;
        const double angle = std::atan2(cross, from * to);

        // Ось, направленная от камеры, на экране поворачивается по часовой стрелке
        // при положительном угле правого вращения; к камере — против.
        const double facing = gizmoAxisVector(axis) * view.forward();
        return facing > 0.0 ? angle : -angle;
    }

    // --- Отрисовка ----------------------------------------------------------------------------

    glscene::Color proxyColor(const wos::WorldObject& object)
    {
        switch (object.category())
        {
        case wos::ObjectCategory::Character:
            return static_cast<const wos::Character&>(object).isAlive() ? kCharacterColor : kDeadColor;
        case wos::ObjectCategory::PhysicalAsset:
            return kPhysicalColor;
        case wos::ObjectCategory::StaticAsset:
            return kStaticColor;
        case wos::ObjectCategory::StructuralAsset:
            return kStructuralColor;
        }
        return glscene::DarkGray;
    }

    void drawProxy(glscene::Renderer& renderer, const ProxyShape& proxy, const glscene::Color* solid,
                   const glscene::Color* wire)
    {
        const osg::Vec3d center = proxy.frame.getTrans();
        switch (proxy.kind)
        {
        case ProxyShape::Kind::Box:
            if (solid != nullptr)
                renderer.DrawBox(proxy.frame, osg::Vec3d(0.0, 0.0, 0.0), proxy.halfExtents, *solid);
            if (wire != nullptr)
                drawBoxWire(renderer, proxy.frame, proxy.halfExtents, *wire);
            break;
        case ProxyShape::Kind::Sphere:
            if (solid != nullptr)
                renderer.DrawSphere(center, proxy.radius, *solid);
            if (wire != nullptr)
                renderer.DrawSphereWires(center, proxy.radius, 12, 8, *wire);
            break;
        case ProxyShape::Kind::Capsule:
        {
            const osg::Vec3d axis = frameAxis(proxy.frame, 1);
            const osg::Vec3d half = axis * proxy.halfHeight;
            const osg::Vec3d from = center - half;
            const osg::Vec3d to = center + half;
            if (solid != nullptr)
            {
                renderer.DrawCylinder(from, to, proxy.radius, *solid);
                renderer.DrawSphere(from, proxy.radius, *solid);
                renderer.DrawSphere(to, proxy.radius, *solid);
            }
            if (wire != nullptr)
            {
                renderer.DrawSphereWires(from, proxy.radius, 12, 8, *wire);
                renderer.DrawSphereWires(to, proxy.radius, 12, 8, *wire);
                const osg::Vec3d x = frameAxis(proxy.frame, 0), z = frameAxis(proxy.frame, 2);
                for (const osg::Vec3d& side : {x, -x, z, -z})
                    renderer.DrawLine(from + side * proxy.radius, to + side * proxy.radius, *wire);
            }
            break;
        }
        }
    }

    void drawObject(glscene::Renderer& renderer, const wos::WorldObject& object, bool selected)
    {
        const glscene::Color color = proxyColor(object);
        const glscene::Color* wire = selected ? &glscene::Orange : nullptr;
        for (const ProxyShape& proxy : objectProxies(object))
            drawProxy(renderer, proxy, &color, wire);
    }

    void drawSelectionWire(glscene::Renderer& renderer, const wos::WorldObject& object)
    {
        for (const ProxyShape& proxy : objectProxies(object))
            drawProxy(renderer, proxy, nullptr, &glscene::Orange);
    }

    osg::Vec3d objectTop(const wos::WorldObject& object)
    {
        double top = -std::numeric_limits<double>::infinity();
        for (const ProxyShape& proxy : objectProxies(object))
        {
            const double center = proxy.frame.getTrans().y;
            double candidate = center;
            switch (proxy.kind)
            {
            case ProxyShape::Kind::Box:
            {
                const osg::Vec3d x = frameAxis(proxy.frame, 0), y = frameAxis(proxy.frame, 1), z = frameAxis(proxy.frame, 2);
                candidate += std::abs(x.y) * proxy.halfExtents.x + std::abs(y.y) * proxy.halfExtents.y
                           + std::abs(z.y) * proxy.halfExtents.z;
                break;
            }
            case ProxyShape::Kind::Sphere:
                candidate += proxy.radius;
                break;
            case ProxyShape::Kind::Capsule:
                candidate += std::abs(frameAxis(proxy.frame, 1).y) * proxy.halfHeight + proxy.radius;
                break;
            }
            top = std::max(top, candidate);
        }
        if (!std::isfinite(top))
            top = object.transform().position.y;
        return osg::Vec3d(object.transform().position.x, top, object.transform().position.z);
    }

    void drawObjectLabel(glscene::Renderer& renderer, const wos::WorldObject& object, const osg::Vec3d& top)
    {
        std::string text = object.name();
        if (object.category() == wos::ObjectCategory::Character
            && !static_cast<const wos::Character&>(object).isAlive())
            text += " (Dead)";
        renderer.DrawLabel(top + osg::Vec3d(0.0, 0.2, 0.0), text.c_str(), glscene::DarkGray);
    }

    void drawGizmo(glscene::Renderer& renderer, const ViewFrame& view, const osg::Vec3d& origin,
                   Tool tool, GizmoAxis hovered)
    {
        if (tool == Tool::Select)
            return;

        const double length = gizmoLength(view, origin);
        const osg::Vec3d tipSize = osg::Vec3d(1.0, 1.0, 1.0) * (length * 0.06);

        for (const GizmoAxis axis : {GizmoAxis::X, GizmoAxis::Y, GizmoAxis::Z})
        {
            const osg::Vec3d direction = gizmoAxisVector(axis);
            const glscene::Color color = axisColor(axis, hovered);

            if (tool == Tool::Rotate)
            {
                // Кольцо в плоскости, перпендикулярной оси.
                osg::Vec3d u, v;
                perpendicularBasis(direction, u, v);
                constexpr int kSegments = 64;
                osg::Vec3d previous = origin + u * length;
                for (int index = 1; index <= kSegments; ++index)
                {
                    const double angle = 2.0 * std::numbers::pi * index / kSegments;
                    const osg::Vec3d point = origin + (u * std::cos(angle) + v * std::sin(angle)) * length;
                    renderer.DrawLine(previous, point, color, kGizmoLineWidth);
                    previous = point;
                }
                continue;
            }

            const osg::Vec3d tip = origin + direction * length;
            renderer.DrawLine(origin, tip, color, kGizmoLineWidth);
            if (tool == Tool::Move)
            {
                // Наконечник-стрелка: конус вдоль оси.
                renderer.DrawCylinder(tip - direction * (length * 0.12), tip, length * 0.045, color);
            }
            else
            {
                // Рукоять масштаба — кубик на конце оси.
                osg::Matrixd frame;
                frame.makeIdentity();
                frame.setTrans(tip);
                renderer.DrawBox(frame, osg::Vec3d(0.0, 0.0, 0.0), tipSize, color);
            }
        }
    }
} // namespace app::worlddraw
