#pragma once

// Transform объекта (Classes § 2.1, § 5.2, § 10): положение, ориентация и масштаб —
// общая инфраструктура для Character и Asset. Визуальная и коллизионная геометрия
// масштабируются вместе с объектом (Classes § 2.5); изменение Transform экземпляра
// не меняет ресурс (§ 2.6).
//
// Соглашения osgMath (Classes § 10): матрица хранит трансляцию в последней строке,
// произведение a * b читается «сначала a, потом b».

#include <string>

#include <osg/Matrixd>
#include <osg/Quatd>
#include <osg/Vec3d>

namespace wos
{
    struct Transform
    {
        osg::Vec3d position;                    // м, в осях мира
        osg::Quatd rotation;                    // единичный кватернион; по умолчанию тождественный
        osg::Vec3d scale{1.0, 1.0, 1.0};        // безразмерный коэффициент по осям объекта, > 0

        // Проверка допустимости (Classes § 11): положение и масштаб конечны, каждый
        // компонент масштаба > 0, кватернион конечен и ненулевой. false — причина в reason.
        bool validate(std::string* reason = nullptr) const;

        // Копия с единичным кватернионом; некорректный кватернион заменяется
        // тождественным (используется только после validate()).
        Transform normalized() const;

        // Матрица объекта в записи osgMath: точка объекта сначала масштабируется,
        // затем поворачивается и переносится. v * matrix() — точка в осях мира.
        osg::Matrixd matrix() const;

        bool operator==(const Transform&) const = default;
    };
} // namespace wos
