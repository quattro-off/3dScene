#pragma once

// Viewport редактора WOS (GUI v0.1 § 5): математика выбора мышью и gizmo, отрисовка
// объектов мира. Моделей ассетов пока нет, поэтому объекты рисуются прокси по
// коллизионным фигурам (Character без модели — капсула ростом человека); игрок
// рисуется моделью плагина character приложением. Renderer только отображает данные
// объектов, игрового состояния не меняет (Classes § 8).
//
// Зависимости: glScene.h (типы и примитивы рендерера), открытые заголовки wos/,
// osgMath. Функции OpenGL вызываются только отрисовкой — внутри кадра; математика
// чистая и тестируется без контекста (gui_tests).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <osg/Matrixd>
#include <osg/Quatd>
#include <osg/Vec2d>
#include <osg/Vec3d>

#include "glScene.h"
#include "wos/World.h"
#include "wos/WorldObject.h"

namespace app::worlddraw
{
    // Луч в осях мира; направление единичное.
    struct Ray
    {
        osg::Vec3d origin;
        osg::Vec3d direction;
    };

    // Кадр, в котором работает проекция: поза камеры как character::CameraOutput::pose
    // (в строках поворота — оси вперёд, вверх, вправо; в переносе — положение),
    // вертикальный угол обзора в градусах и размер кадра в пикселях.
    struct ViewFrame
    {
        osg::Matrixd pose;
        double fovy = 60.0;
        float width = 1.0f;
        float height = 1.0f;

        osg::Vec3d eye() const { return pose.getTrans(); }
        osg::Vec3d forward() const { return osg::Vec3d(pose(0, 0), pose(0, 1), pose(0, 2)); }
        osg::Vec3d up() const { return osg::Vec3d(pose(1, 0), pose(1, 1), pose(1, 2)); }
        osg::Vec3d right() const { return osg::Vec3d(pose(2, 0), pose(2, 1), pose(2, 2)); }
    };

    // Луч через точку экрана (пиксели кадра, левый верхний угол).
    Ray screenRay(const ViewFrame& view, float x, float y);

    // Экранные координаты точки мира; false — точка за камерой.
    bool projectPoint(const ViewFrame& view, const osg::Vec3d& point, float& x, float& y);

    // Длина в пикселях единичного отрезка, перпендикулярного взгляду, в точке world:
    // для gizmo постоянного экранного размера.
    float pixelsPerUnit(const ViewFrame& view, const osg::Vec3d& world);

    // Расстояние вдоль луча до фигуры; nullopt — луч мимо или начинается внутри фигуры.
    std::optional<double> intersectSphere(const Ray& ray, const osg::Vec3d& center, double radius);
    std::optional<double> intersectBox(const Ray& ray, const osg::Matrixd& frame,
                                       const osg::Vec3d& halfSize);
    std::optional<double> intersectCapsule(const Ray& ray, const osg::Vec3d& from,
                                           const osg::Vec3d& to, double radius);

    // --- Прокси объектов ---------------------------------------------------------------

    // Геометрия, заменяющая объект в viewport: фигура в ортонормальной рамке
    // (оси фигуры в осях мира, перенос — центр), размеры в метрах.
    struct ProxyShape
    {
        enum class Kind : uint8_t { Box, Sphere, Capsule };
        Kind kind = Kind::Box;
        osg::Matrixd frame;
        osg::Vec3d halfExtents;                 // Box
        double radius = 0.0;                    // Sphere, Capsule
        double halfHeight = 0.0;                // Capsule: половина длины цилиндрической части вдоль Y рамки
    };

    // Персонаж без модели: капсула ростом Character::height (1,8 м).
    constexpr double kCharacterHeight = 1.8;
    constexpr double kCharacterRadius = 0.3;

    // Прокси объекта: коллизионные фигуры ассетов, капсула персонажа. Положение,
    // ориентация и масштаб — Transform объекта (визуальная геометрия масштабируется
    // вместе с объектом, Classes § 2.5).
    std::vector<ProxyShape> objectProxies(const wos::WorldObject& object);
    std::optional<double> intersectProxy(const Ray& ray, const ProxyShape& proxy);

    // Объект, ближайший к лучу; недействительный id — мимо всех.
    wos::ObjectID pickObject(const Ray& ray, const wos::World& world);

    // --- Gizmo ----------------------------------------------------------------------------

    // Инструмент трансформации (GUI v0.1 § 5): выбор, перемещение, поворот, масштаб.
    enum class Tool : uint8_t { Select, Move, Rotate, Scale };

    enum class GizmoAxis : uint8_t { None, X, Y, Z };

    struct GizmoHit
    {
        GizmoAxis axis = GizmoAxis::None;
        float distance = 0.0f;                  // пиксели от точки экрана до рукояти
    };

    // Длина рукояток gizmo постоянна на экране: доля расстояния до камеры.
    constexpr double kGizmoScreenFraction = 0.18;

    // Ось рукояти gizmo в осях мира (gizmo объекту не поворачивается).
    osg::Vec3d gizmoAxisVector(GizmoAxis axis);

    // Длина рукоятей (м) в точке origin.
    double gizmoLength(const ViewFrame& view, const osg::Vec3d& origin);

    // Рукоять (отрезок origin → origin + ось × length) ближе tolerancePx к точке экрана.
    GizmoHit hitGizmoHandles(const ViewFrame& view, const osg::Vec3d& origin, double length,
                             float x, float y, float tolerancePx);

    // Кольцо поворота вокруг оси (окружность радиуса length) ближе tolerancePx к точке.
    GizmoHit hitGizmoRings(const ViewFrame& view, const osg::Vec3d& origin, double length,
                           float x, float y, float tolerancePx);

    // Перемещение вдоль оси (м), соответствующее смещению мыши (пиксели): проекция
    // смещения на экранное направление оси.
    double axisTranslation(const ViewFrame& view, const osg::Vec3d& origin, GizmoAxis axis,
                           double dx, double dy);

    // Изменение масштаба вдоль оси: +1 на длину смещения мыши, равную экранной длине
    // одного метра вдоль оси.
    double axisScaleDelta(const ViewFrame& view, const osg::Vec3d& origin, GizmoAxis axis,
                          double dx, double dy);

    // Угол поворота (рад) вокруг оси по движению мыши вокруг центра gizmo: угол между
    // радиус-векторами начальной и текущей точек, знак — так, чтобы кольцо следовало
    // за мышью (правое вращение; ось от камеры меняет знак).
    double ringRotation(const ViewFrame& view, const osg::Vec3d& origin, GizmoAxis axis,
                        const osg::Vec2d& startPx, const osg::Vec2d& nowPx);

    // --- Отрисовка (внутри кадра glscene::Renderer) -----------------------------------------

    // Цвета прокси по категориям; выделение — glscene::Orange.
    glscene::Color proxyColor(const wos::WorldObject& object);

    // Фигура прокси: заливка solid и/или каркас wire (выделение); любой может быть нулём.
    void drawProxy(glscene::Renderer& renderer, const ProxyShape& proxy, const glscene::Color* solid,
                   const glscene::Color* wire);

    // Объект прокси; selected — оранжевый каркас.
    void drawObject(glscene::Renderer& renderer, const wos::WorldObject& object, bool selected);

    // Только оранжевый каркас выделения (для объектов, рисуемых моделью).
    void drawSelectionWire(glscene::Renderer& renderer, const wos::WorldObject& object);

    // Подпись имени над объектом (выделенный объект).
    void drawObjectLabel(glscene::Renderer& renderer, const wos::WorldObject& object,
                         const osg::Vec3d& top);

    // Верхняя точка прокси объекта (для подписи).
    osg::Vec3d objectTop(const wos::WorldObject& object);

    // Gizmo в точке origin: рукояти перемещения/масштаба или кольца поворота;
    // hovered — ось под мышью (подсвечивается).
    void drawGizmo(glscene::Renderer& renderer, const ViewFrame& view, const osg::Vec3d& origin,
                   Tool tool, GizmoAxis hovered);
} // namespace app::worlddraw
