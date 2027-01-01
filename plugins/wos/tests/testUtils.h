#pragma once

// Общие помощники тестов ядра WOS: описания объектов каждой категории, временный
// файл, чтение текста, сравнение ориентаций.

#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "wos/ObjectFactory.h"
#include "wos/World.h"
#include "wos/WorldObject.h"

namespace test
{
    inline wos::ObjectState characterState(const std::string& name = "Character_01")
    {
        wos::ObjectState state = wos::makeObjectState(wos::ObjectCategory::Character, name, "characters/hero");
        state.transform.position = osg::Vec3d(1.0, 0.0, 2.0);
        return state;
    }

    inline wos::ObjectState physicalState(const std::string& name = "Crate_01")
    {
        wos::ObjectState state = wos::makeObjectState(wos::ObjectCategory::PhysicalAsset, name, "assets/crate");
        state.transform.position = osg::Vec3d(0.0, 0.3, 0.0);
        state.physical.physics.mass = 20.0;
        state.physical.collision = wos::CollisionShape::box(osg::Vec3d(0.3, 0.3, 0.3));
        state.physical.durability.maxDurability = 50.0;
        state.physical.durability.currentDurability = 50.0;
        return state;
    }

    inline wos::ObjectState staticState(const std::string& name = "Ground")
    {
        wos::ObjectState state = wos::makeObjectState(wos::ObjectCategory::StaticAsset, name, "assets/ground");
        state.staticAsset.collisions = {wos::CollisionShape::box(osg::Vec3d(50.0, 0.5, 50.0), osg::Vec3d(0.0, -0.5, 0.0))};
        return state;
    }

    inline wos::ObjectState structuralState(const std::string& name = "Building_01")
    {
        wos::ObjectState state = wos::makeObjectState(wos::ObjectCategory::StructuralAsset, name, "assets/hangar");
        state.structural.collisions = {
            wos::CollisionShape::box(osg::Vec3d(6.0, 3.0, 8.0), osg::Vec3d(0.0, 3.0, 0.0)),
            wos::CollisionShape::capsule(1.0, 0.4, osg::Vec3d(7.0, 1.4, 0.0)),
            wos::CollisionShape::sphere(0.5, osg::Vec3d(-7.0, 0.5, 0.0))};
        return state;
    }

    // Временный файл с уникальным именем; удаляется в деструкторе.
    class TempFile
    {
    public:
        explicit TempFile(const std::string& suffix = ".xml")
        {
            static std::uint64_t counter = 0;
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            path_ = std::filesystem::temp_directory_path()
                  / ("scene3d_wos_" + std::to_string(stamp) + "_" + std::to_string(counter++) + suffix);
        }

        ~TempFile()
        {
            std::error_code ignored;
            std::filesystem::remove(path_, ignored);
            std::filesystem::remove(path_.string() + ".tmp", ignored);
        }

        TempFile(const TempFile&) = delete;
        TempFile& operator=(const TempFile&) = delete;

        std::string path() const { return path_.string(); }

    private:
        std::filesystem::path path_;
    };

    inline std::string readText(const std::string& path)
    {
        std::ifstream stream(path, std::ios::binary);
        std::ostringstream text;
        text << stream.rdbuf();
        return text.str();
    }

    inline void writeText(const std::string& path, const std::string& text)
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << text;
    }

    // Две ориентации задают один поворот (кватернионы могут отличаться знаком).
    inline bool sameRotation(const osg::Quatd& a, const osg::Quatd& b)
    {
        return std::abs(a.w() * b.w() + a.x() * b.x() + a.y() * b.y() + a.z() * b.z()) > 1.0 - 1e-12;
    }

    // Поворот вокруг оси на угол (радианы).
    inline osg::Quatd rot(char axis, double angle)
    {
        const double v[3] = {axis == 'x' ? 1.0 : 0.0, axis == 'y' ? 1.0 : 0.0, axis == 'z' ? 1.0 : 0.0};
        return osg::Quatd(angle, osg::Vec3d(v[0], v[1], v[2]));
    }

    // Создаёт объект через фабрику и регистрирует в реестре с данным id.
    inline wos::WorldObject* registerObject(wos::ObjectRegistry& registry, const wos::ObjectState& state, uint64_t id)
    {
        auto object = wos::ObjectFactory::create(state);
        EXPECT_TRUE(object) << object.error().text();
        if (!object)
            return nullptr;
        const wos::ObjectID objectId = wos::ObjectID::of(id);
        auto added = registry.add(std::move(*object), objectId);
        EXPECT_TRUE(added) << added.error().text();
        return registry.find(objectId);
    }
} // namespace test
