#pragma once

// Общие помощники тестов плагина Ragdoll.

#include <ed/string.h>

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <set>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "skeleton.h"
#include "mathCompat.h"
#include "ragdoll/ragdollProfile.h"
#include "ragdoll/skeletonAdapter.h"
#include "ragdoll/skeletonMapping.h"
#include "ragdoll/ragdollTypes.h"

namespace test
{
    // Пути к skeleton.xml и к профилю typeV_human.xml: задаются в main() из argv[1]
    // и argv[2]; по умолчанию файлы ищутся относительно каталога приложения.
    ed::string& skeletonPath();
    ed::string& profilePath();

    inline std::string profilePathText()
    {
        return std::string(profilePath().c_str());
    }

    // Содержимое текстового файла.
    inline std::string readText(const std::string& path)
    {
        std::ifstream stream(path, std::ios::binary);
        std::ostringstream text;
        text << stream.rdbuf();
        return text.str();
    }

    // Записывает файл с уникальным именем во временный каталог и возвращает его путь.
    inline std::string writeTempFile(const std::string& name, const std::string& content)
    {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / name;
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << content;
        return path.string();
    }

    // Заменяет в text все вхождения what на with; возвращает число замен.
    inline size_t replaceAll(std::string& text, const std::string& what, const std::string& with)
    {
        size_t count = 0;
        for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size()))
        {
            text.replace(at, what.size(), with);
            ++count;
        }
        return count;
    }

    // Имена костей по идентификаторам.
    inline std::set<std::string> boneNames(const skel::Skeleton& skeleton,
                                           const std::vector<uint32_t>& bones)
    {
        std::set<std::string> names;
        for (const uint32_t bone : bones)
            names.insert(std::string(skeleton.bones[bone]->get_id().c_str()));
        return names;
    }

    inline std::set<std::string> boneNames(std::initializer_list<const char*> bones)
    {
        std::set<std::string> names;
        for (const char* bone : bones) names.insert(bone);
        return names;
    }

    // Угол между ориентациями, радианы.
    inline double rotationBetween(const osg::Quatd& a, const osg::Quatd& b)
    {
        osg::Quatd relative = a.conj() * b;
        osg::normalize(relative);
        double angle = 0.0;
        osg::Vec3d axis;
        relative.getRotate(angle, axis);
        return angle > std::numbers::pi ? 2.0 * std::numbers::pi - angle : angle;
    }

    // Путь свободного падения за substepsDone подшагов длительности substep в дискретности
    // движка. Jolt интегрирует симплектическим Эйлером (сначала скорость, затем
    // положение), поэтому путь равен g*h^2*n*(n+1)/2 (n --- число подшагов): парабола
    // g*t^2/2, сдвинутая на половину подшага. Относительное превышение над g*t^2/2 равно
    // 1/n: за 1 с при двух подшагах на шаг --- 0,83 %, за 0,25 с --- 3,3 %.
    inline double freeFallDistance(double gravity, size_t substepsDone, double substep)
    {
        const double n = double(substepsDone);
        return 0.5 * gravity * substep * substep * n * (n + 1.0);
    }

    // Относительный запас к пути свободного падения: допуск 1 % и уменьшение пути
    // линейным демпфированием (примерно damping*t/3 за время t).
    inline double freeFallTolerance(double damping, double time)
    {
        return 0.01 + damping * time / 3.0;
    }

    // Скелет typeV, его адаптер, профиль typeV_human.xml и соответствие костей.
    class TypeVFixture : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            ASSERT_TRUE(skeleton.load(skeletonPath()));
            adapter.reset(ragdoll::createSkeletonAdapter(skeleton).release());
            ASSERT_NE(adapter, nullptr);
            ASSERT_TRUE(ragdoll::loadRagdollProfile(profilePathText(), *adapter, profile, error, &report))
                << error;
            ASSERT_TRUE(adapter->setProfile(profile, error)) << error;
            ASSERT_TRUE(ragdoll::SkeletonMapping::build(skeleton, profile, mapping, error)) << error;
        }

        // Индекс кости по идентификатору.
        uint32_t bone(const char* id) const
        {
            return adapter->boneIndex(id);
        }

        // Кость по идентификатору.
        skel::Bone& boneRef(const char* id) const
        {
            return *skeleton.bones[bone(id)];
        }

        // Мировое преобразование кости в текущей позе.
        ragdoll::BodyTransform transformOf(const char* id) const
        {
            ragdoll::BodyTransform transform;
            EXPECT_TRUE(adapter->boneTransform(bone(id), transform)) << id;
            return transform;
        }

        ragdoll::BodyTransform bindTransformOf(const char* id) const
        {
            ragdoll::BodyTransform transform;
            EXPECT_TRUE(adapter->bindBoneTransform(bone(id), transform)) << id;
            return transform;
        }

        // Поза, в которой каждое тело повёрнуто на rotation вокруг точки pivot и
        // сдвинуто на offset.
        ragdoll::SkeletonPose rigidlyMoved(const osg::Quatd& rotation, const osg::Vec3d& pivot,
                                           const osg::Vec3d& offset) const
        {
            ragdoll::SkeletonPose pose = adapter->readPose();
            for (ragdoll::BodyTransform& body : pose)
            {
                body.position = rotation * (body.position - pivot) + pivot + offset;
                // Мировой поворот ориентации в записи osgMath: сначала прежняя ориентация.
                body.orientation = body.orientation * rotation;
            }
            return pose;
        }

        skel::Skeleton skeleton;
        std::unique_ptr<ragdoll::SkeletonAdapter> adapter;
        ragdoll::RagdollProfile profile;
        ragdoll::SkeletonMapping mapping;
        std::string error;
        std::string report;
    };
}

// Макрос TEST_F собирает имя класса теста из идентификатора без пространства имён.
using TypeVFixture = test::TypeVFixture;
