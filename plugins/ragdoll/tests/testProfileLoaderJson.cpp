#include "testUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <string>

// Загрузка профиля из JSON (дубль testProfileLoader.cpp): typeV_human.json должен
// давать тот же профиль, что и typeV_human.xml, --- те же разобранные поля и те же
// величины, выведенные по bind pose скелета. Валидация и вывод величин в
// loadRagdollProfileJson переиспользуют XML-код, поэтому совпадение означает,
// что формат JSON эквивалентен XML.

namespace
{
    namespace fs = std::filesystem;

    // Путь к typeV_human.json: тот же каталог, что и у typeV_human.xml.
    std::string profileJsonPath()
    {
        return (fs::path(test::profilePathText()).parent_path() / "typeV_human.json").string();
    }

    void expectVecNear(const osg::Vec3d& a, const osg::Vec3d& b, double tolerance,
                       const std::string& what)
    {
        EXPECT_NEAR(a[0], b[0], tolerance) << what;
        EXPECT_NEAR(a[1], b[1], tolerance) << what;
        EXPECT_NEAR(a[2], b[2], tolerance) << what;
    }

    //XML- и JSON-загрузчики парсят одинаковые десятичные записи одинаковым
    //strtod, поэтому расхождения не ожидается; допуск ловит лишь реальные ошибки.
    constexpr double kTol = 1.0e-12;
}

TEST_F(TypeVFixture, JsonProfileMatchesXml)
{
    ragdoll::RagdollProfile fromXml;
    ragdoll::RagdollProfile fromJson;
    std::string reportXml;
    std::string reportJson;

    ASSERT_TRUE(ragdoll::loadRagdollProfile(test::profilePathText(), *adapter, fromXml, error, &reportXml))
        << error;
    ASSERT_TRUE(ragdoll::loadRagdollProfileJson(profileJsonPath(), *adapter, fromJson, error, &reportJson))
        << error;

    // Верхний уровень.
    EXPECT_EQ(fromJson.version, fromXml.version);
    EXPECT_EQ(fromJson.status, fromXml.status);
    EXPECT_EQ(fromJson.source, fromXml.source);
    expectVecNear(fromJson.forward, fromXml.forward, kTol, "forward");
    expectVecNear(fromJson.up, fromXml.up, kTol, "up");
    ASSERT_EQ(fromJson.bodies.size(), fromXml.bodies.size());
    EXPECT_EQ(fromJson.joints.size(), fromXml.joints.size());
    EXPECT_EQ(fromJson.disabledCollisionPairs.size(), fromXml.disabledCollisionPairs.size());

    // Мир.
    EXPECT_NEAR(fromJson.world.totalMass, fromXml.world.totalMass, kTol);
    expectVecNear(fromJson.world.gravity, fromXml.world.gravity, kTol, "gravity");
    EXPECT_NEAR(fromJson.world.fixedTimestep, fromXml.world.fixedTimestep, kTol);
    EXPECT_EQ(fromJson.world.substeps, fromXml.world.substeps);
    EXPECT_EQ(fromJson.world.maxStepsPerFrame, fromXml.world.maxStepsPerFrame);
    EXPECT_NEAR(fromJson.world.maxMassRatio, fromXml.world.maxMassRatio, kTol);
    EXPECT_EQ(fromJson.world.massStabilizationEnabled, fromXml.world.massStabilizationEnabled);
    EXPECT_NEAR(fromJson.world.stabilization.linearSpeedThreshold,
                fromXml.world.stabilization.linearSpeedThreshold, kTol);
    EXPECT_NEAR(fromJson.world.stabilization.angularSpeedThreshold,
                fromXml.world.stabilization.angularSpeedThreshold, kTol);
    EXPECT_NEAR(fromJson.world.stabilization.positionDeltaThreshold,
                fromXml.world.stabilization.positionDeltaThreshold, kTol);
    EXPECT_NEAR(fromJson.world.stabilization.rotationDeltaThreshold,
                fromXml.world.stabilization.rotationDeltaThreshold, kTol);
    EXPECT_NEAR(fromJson.world.stabilization.confirmationTime,
                fromXml.world.stabilization.confirmationTime, kTol);
    EXPECT_NEAR(fromJson.world.stabilization.maxActiveTime,
                fromXml.world.stabilization.maxActiveTime, kTol);
    EXPECT_NEAR(fromJson.world.stabilization.killHeight,
                fromXml.world.stabilization.killHeight, kTol);

    // Тела: разобранные поля и выведенные по bind pose.
    for (size_t i = 0; i < fromXml.bodies.size(); ++i)
    {
        const ragdoll::BodySettings& a = fromXml.bodies[i];
        const ragdoll::BodySettings& b = fromJson.bodies[i];
        SCOPED_TRACE(a.id);
        EXPECT_EQ(b.id, a.id);
        EXPECT_EQ(b.driver, a.driver);
        EXPECT_EQ(b.tip, a.tip);
        EXPECT_NEAR(b.mass, a.mass, kTol);
        EXPECT_EQ(b.frame, a.frame);
        EXPECT_EQ(b.collider.type, a.collider.type);
        expectVecNear(b.collider.halfExtents, a.collider.halfExtents, kTol, "halfExtents");
        EXPECT_NEAR(b.collider.radius, a.collider.radius, kTol);
        expectVecNear(b.collider.position, a.collider.position, kTol, "collider.position");
        EXPECT_NEAR(b.friction, a.friction, kTol);
        EXPECT_NEAR(b.restitution, a.restitution, kTol);
        EXPECT_NEAR(b.linearDamping, a.linearDamping, kTol);
        EXPECT_NEAR(b.angularDamping, a.angularDamping, kTol);
        EXPECT_NEAR(b.maxLinearVelocity, a.maxLinearVelocity, kTol);
        EXPECT_NEAR(b.maxAngularVelocity, a.maxAngularVelocity, kTol);
        EXPECT_EQ(b.hasInertia, a.hasInertia);
        EXPECT_NEAR(b.segmentLength, a.segmentLength, kTol);
        expectVecNear(b.segment, a.segment, kTol, "segment");
        expectVecNear(b.centerOfMass, a.centerOfMass, kTol, "centerOfMass");
        EXPECT_TRUE(test::rotationBetween(b.boneToBody, a.boneToBody) < 1.0e-9) << "boneToBody";
    }

    // Соединения.
    for (size_t i = 0; i < fromXml.joints.size(); ++i)
    {
        const ragdoll::JointSettings& a = fromXml.joints[i];
        const ragdoll::JointSettings& b = fromJson.joints[i];
        SCOPED_TRACE(a.parent + " -> " + a.child);
        EXPECT_EQ(b.parent, a.parent);
        EXPECT_EQ(b.child, a.child);
        EXPECT_EQ(b.type, a.type);
        EXPECT_EQ(b.bend, a.bend);
        EXPECT_NEAR(b.flexionMin, a.flexionMin, kTol);
        EXPECT_NEAR(b.flexionMax, a.flexionMax, kTol);
        EXPECT_NEAR(b.lateralMin, a.lateralMin, kTol);
        EXPECT_NEAR(b.lateralMax, a.lateralMax, kTol);
        EXPECT_NEAR(b.twistMin, a.twistMin, kTol);
        EXPECT_NEAR(b.twistMax, a.twistMax, kTol);
        EXPECT_NEAR(b.hingeMin, a.hingeMin, kTol);
        EXPECT_NEAR(b.hingeMax, a.hingeMax, kTol);
        EXPECT_NEAR(b.swingHalfAngle, a.swingHalfAngle, kTol);
        expectVecNear(b.segment, a.segment, kTol, "joint.segment");
        expectVecNear(b.flexionAxis, a.flexionAxis, kTol, "flexionAxis");
        expectVecNear(b.lateralAxis, a.lateralAxis, kTol, "lateralAxis");
    }

    // Пары self-collision.
    for (size_t i = 0; i < fromXml.disabledCollisionPairs.size(); ++i)
    {
        EXPECT_EQ(fromJson.disabledCollisionPairs[i].first, fromXml.disabledCollisionPairs[i].first);
        EXPECT_EQ(fromJson.disabledCollisionPairs[i].second, fromXml.disabledCollisionPairs[i].second);
    }

    // Рамки тел в bind pose.
    ASSERT_EQ(fromJson.bindPose.size(), fromXml.bindPose.size());
    for (size_t i = 0; i < fromXml.bindPose.size(); ++i)
    {
        SCOPED_TRACE(i);
        expectVecNear(fromJson.bindPose[i].position, fromXml.bindPose[i].position, kTol,
                      "bindPose.position");
        EXPECT_TRUE(test::rotationBetween(fromJson.bindPose[i].orientation,
                                          fromXml.bindPose[i].orientation) < 1.0e-9)
            << "bindPose.orientation";
    }

    // Отчёт загрузки совпадает (коррекция масс прошла одинаково).
    EXPECT_EQ(reportJson, reportXml);
}

TEST_F(TypeVFixture, JsonRejectsMalformed)
{
    ragdoll::RagdollProfile rejected;
    std::string rep;

    // Нет файла.
    EXPECT_FALSE(ragdoll::loadRagdollProfileJson("no/such/profile.json", *adapter, rejected, error));
    EXPECT_FALSE(error.empty());

    // Битый JSON.
    EXPECT_FALSE(ragdoll::loadRagdollProfileJson(
        test::writeTempFile("ragdoll_json_garbage.json", "{not json"), *adapter, rejected, error, &rep));
    EXPECT_FALSE(error.empty());

    // Нет корневого элемента.
    EXPECT_FALSE(ragdoll::loadRagdollProfileJson(
        test::writeTempFile("ragdoll_json_root.json", "{}"), *adapter, rejected, error, &rep));
    EXPECT_NE(error.find("root element"), std::string::npos) << error;

    // Неверная версия формата.
    std::string text = test::readText(profileJsonPath());
    ASSERT_EQ(test::replaceAll(text, "\"version\": 2", "\"version\": 1"), 1u);
    EXPECT_FALSE(ragdoll::loadRagdollProfileJson(
        test::writeTempFile("ragdoll_json_version.json", text), *adapter, rejected, error, &rep));
    EXPECT_NE(error.find("version"), std::string::npos) << error;

    // Несовпадение суммы масс тел с totalMass --- валидация переиспользуется,
    // сообщение то же, что у XML-загрузчика.
    text = test::readText(profileJsonPath());
    ASSERT_EQ(test::replaceAll(text, "\"mass\": 6.48", "\"mass\": 5.48"), 1u);
    EXPECT_FALSE(ragdoll::loadRagdollProfileJson(
        test::writeTempFile("ragdoll_json_mass.json", text), *adapter, rejected, error, &rep));
    EXPECT_NE(error.find("sum of body masses"), std::string::npos) << error;
}