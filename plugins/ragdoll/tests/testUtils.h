#pragma once

// Общие помощники тестов плагина Ragdoll.

#include <ed/string.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <memory>
#include <numbers>
#include <set>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include <osg/Quatd>
#include <osg/Vec3d>

#include "skeleton.h"
#include <osg/mathCompat.h>
#include "ragdoll/poseConverter.h"
#include "ragdoll/ragdollProfile.h"
#include "ragdoll/skeletonAdapter.h"
#include "ragdoll/skeletonMapping.h"
#include "ragdoll/ragdollTypes.h"

namespace test
{
    // Пути к skeleton.xml и к профилю typeV_human.xml: задаются в main() из argv[1]
    // и argv[2]; по умолчанию --- ../animations/skeleton.xml и
    // ../plugins/ragdoll/profiles/typeV_human.xml относительно рабочего каталога (build/).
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

    // --- Суставы (спецификация § 10.7, § 12.3; ТЗ § 12, п. 7) -----------------------

    // Соединение parent -> child; nullptr --- соединения нет.
    inline const ragdoll::JointSettings* findJoint(const ragdoll::RagdollProfile& profile,
                                                   const char* parent, const char* child)
    {
        for (const ragdoll::JointSettings& joint : profile.joints)
            if (joint.parent == parent && joint.child == child) return &joint;
        return nullptr;
    }

    // Градусы в радианы и обратно.
    inline double toRadians(double degrees) { return degrees * std::numbers::pi / 180.0; }
    inline double toDegrees(double radians) { return radians * 180.0 / std::numbers::pi; }

    // Поворот тела с момента bind pose --- мировой поворот, переводящий рамку тела из
    // ориентации bind в ориентацию now (запись osgMath: применяется сначала левый
    // сомножитель, поэтому «сначала inverse(bind), затем now» --- это bind^-1 * now).
    inline osg::Quatd rotationSinceBind(const ragdoll::BodyTransform& now, const ragdoll::BodyTransform& bind)
    {
        osg::Quatd rotation = bind.orientation.conj() * now.orientation;
        osg::normalize(rotation);
        return rotation;
    }

    // Поворот дочернего тела относительно родителя с момента bind pose, выраженный в
    // осях родителя в bind pose (сравнивается с анатомическими осями соединения):
    // «сначала поворот дочернего тела, затем обратный поворот родителя».
    inline osg::Quatd relativeJointRotation(const ragdoll::SkeletonPose& now,
                                            const ragdoll::RagdollProfile& profile,
                                            const ragdoll::JointSettings& joint)
    {
        const size_t parent = profile.bodyIndex(joint.parent);
        const size_t child = profile.bodyIndex(joint.child);
        osg::Quatd relative = rotationSinceBind(now[child], profile.bindPose[child]) *
                              rotationSinceBind(now[parent], profile.bindPose[parent]).conj();
        osg::normalize(relative);
        return relative;
    }

    // Угол поворота relative вокруг единичной оси, радианы, со знаком по правилу правой
    // руки; угол поворота берётся кратчайшим (не более 180 градусов).
    inline double signedAngle(const osg::Quatd& relative, const osg::Vec3d& axis)
    {
        double angle = 0.0;
        osg::Vec3d direction;
        relative.getRotate(angle, direction);
        if (angle > std::numbers::pi) angle -= 2.0 * std::numbers::pi;
        return (direction * axis >= 0.0) ? angle : -angle;
    }

    // Величина поворота, не совпадающего с поворотом на angle вокруг оси: угол между
    // relative и этим поворотом, радианы (для шарнира --- поворот вне оси шарнира).
    inline double offAxisAngle(const osg::Quatd& relative, const osg::Vec3d& axis)
    {
        osg::Quatd onAxis(signedAngle(relative, axis), axis);
        osg::normalize(onAxis);
        return rotationBetween(relative, onAxis);
    }

    // Разложение relative = twist * swing (в записи osgMath: сначала качание, затем
    // скручивание вокруг axis) --- такое же разложение применяет движок Jolt к
    // повороту соединения. offAxisAngle для этого не годится: чистое качание на угол
    // θ он даёт как 2·acos(cos²(θ/2)), то есть больше θ.
    struct SwingTwist
    {
        double twist = 0.0;     // скручивание вокруг axis, радианы, со знаком, кратчайшее
        double swing = 0.0;     // величина качания: поворот вокруг осей, перпендикулярных axis
    };

    inline SwingTwist decomposeSwingTwist(const osg::Quatd& relative, const osg::Vec3d& axis)
    {
        const double along = relative.x() * axis[0] + relative.y() * axis[1] + relative.z() * axis[2];
        const double twistNorm = std::sqrt(relative.w() * relative.w() + along * along);
        SwingTwist result;
        result.twist = 2.0 * std::atan2(relative.w() < 0.0 ? -along : along, std::abs(relative.w()));
        result.swing = 2.0 * std::atan2(std::sqrt(std::max(0.0, 1.0 - twistNorm * twistNorm)), twistNorm);
        return result;
    }

    // Углы сустава sixDof в рамке ограничения (§ 12.3), радианы: twist --- вокруг
    // сегмента, flexion --- сгибание, lateral --- отведение (положительное --- в
    // положительную сторону анатомической оси отведения). Разложение q = swing * twist
    // такое же, как в SwingTwistConstraintPart движка Jolt.
    struct JointAngles
    {
        double twist = 0.0;
        double flexion = 0.0;
        double lateral = 0.0;
    };

    inline JointAngles sixDofJointAngles(const osg::Quatd& relative, const ragdoll::AnatomicalAxes& axes)
    {
        JointAngles result;
        ragdoll::JointFrame frame;
        if (!ragdoll::PoseConverter::jointFrame(axes, frame))
        {
            result.twist = result.flexion = result.lateral = std::numeric_limits<double>::quiet_NaN();
            return result;
        }

        // Рамка ограничения: строки поворота --- образы осей рамки в bind pose.
        const osg::Vec3d* images[3] = {&frame.twistAxis, &frame.flexionAxis, &frame.lateralAxis};
        osg::Matrixd basis;
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column)
                basis(row, column) = row == column ? 1.0 : 0.0;
        for (int row = 0; row < 3; ++row)
            for (int column = 0; column < 3; ++column)
                basis(row, column) = (*images[row])[column];

        // Поворот в осях рамки: сначала рамка (её оси --- образы осей рамки в bind pose),
        // затем поворот, затем обратная рамка; в записи osgMath сомножители применяются
        // слева направо.
        const osg::Quatd toFrame = osg::quatFromMatrix(basis);
        osg::Quatd local = toFrame * relative * toFrame.conj();
        osg::normalize(local);

        // Двойное покрытие: угол twist берётся кратчайшим, как и у Jolt.
        double x = local.x(), y = local.y(), z = local.z(), w = local.w();
        if (w < 0.0)
        {
            x = -x;
            y = -y;
            z = -z;
            w = -w;
        }

        const double swingNorm = std::sqrt(w * w + x * x);
        if (swingNorm <= 0.0) return result;      // поворот на 180 градусов вокруг оси качания
        result.twist = 2.0 * std::atan2(x, w);
        result.flexion = 2.0 * std::atan2((w * y - x * z) / swingNorm, swingNorm);
        result.lateral = 2.0 * std::atan2(frame.lateralSign * (w * z + x * y) / swingNorm, swingNorm);
        return result;
    }

    // Расхождение суставной точки соединения, м: начало рамки дочернего тела против
    // точки, закреплённой в рамке родителя с момента bind pose.
    inline double jointAnchorGap(const ragdoll::SkeletonPose& now, const ragdoll::RagdollProfile& profile,
                                 const ragdoll::JointSettings& joint)
    {
        const size_t parent = profile.bodyIndex(joint.parent);
        const size_t child = profile.bodyIndex(joint.child);
        const osg::Vec3d local = profile.bindPose[parent].orientation.conj() *
                                 (profile.bindPose[child].position - profile.bindPose[parent].position);
        const osg::Vec3d anchor = now[parent].position + now[parent].orientation * local;
        return (now[child].position - anchor).length();
    }

    // Превышение пределов соединения, градусы: по всем осям, для шарнира --- и поворот
    // вне оси шарнира.
    inline double limitOvershoot(const ragdoll::JointSettings& joint, const ragdoll::RagdollProfile& profile,
                                 const ragdoll::SkeletonPose& now)
    {
        const osg::Quatd relative = relativeJointRotation(now, profile, joint);
        double over = 0.0;
        const auto add = [&](double angle, double low, double high)
        {
            over = std::max({over, toDegrees(low - angle), toDegrees(angle - high)});
        };
        if (joint.type == ragdoll::JointType::Hinge)
        {
            add(signedAngle(relative, joint.flexionAxis), toRadians(joint.hingeMin), toRadians(joint.hingeMax));
            over = std::max(over, toDegrees(offAxisAngle(relative, joint.flexionAxis)));
        }
        else if (joint.type == ragdoll::JointType::SixDof)
        {
            const JointAngles angles =
                sixDofJointAngles(relative, {joint.segment, joint.flexionAxis, joint.lateralAxis});
            add(angles.twist, toRadians(joint.twistMin), toRadians(joint.twistMax));
            add(angles.flexion, toRadians(joint.flexionMin), toRadians(joint.flexionMax));
            add(angles.lateral, toRadians(joint.lateralMin), toRadians(joint.lateralMax));
        }
        else
        {
            const SwingTwist swingTwist = decomposeSwingTwist(relative, joint.segment);
            add(swingTwist.twist, toRadians(joint.twistMin), toRadians(joint.twistMax));
            over = std::max(over, toDegrees(swingTwist.swing - toRadians(joint.swingHalfAngle)));
        }
        return over;
    }

    // Наибольшие по соединениям экземпляра расхождение суставных точек (м) и превышение
    // пределов (градусы).
    inline double maxAnchorGap(const ragdoll::SkeletonPose& now, const ragdoll::RagdollProfile& profile)
    {
        double gap = 0.0;
        for (const ragdoll::JointSettings& joint : profile.joints)
            gap = std::max(gap, jointAnchorGap(now, profile, joint));
        return gap;
    }

    inline double maxLimitOvershoot(const ragdoll::SkeletonPose& now, const ragdoll::RagdollProfile& profile)
    {
        double over = 0.0;
        for (const ragdoll::JointSettings& joint : profile.joints)
            over = std::max(over, limitOvershoot(joint, profile, now));
        return over;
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
