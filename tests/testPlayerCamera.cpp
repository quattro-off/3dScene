#include "playerCamera.h"

#include "CameraRig.h"
#include "character/Character.h"

#include <gtest/gtest.h>

#include <format>
#include <iterator>
#include <string>

// Препятствия для камеры игрока (source/playerCamera.h): пол. Риг проверяет
// препятствия сферой своего радиуса коллизий (0,25 м); для пола зазор меньше -
// иначе лёжа, с глазами в 0,25 м от пола, третий вид при любом взгляде вверх
// прижимал камеру к голове и скрывал тело.

namespace
{
    constexpr double   kDt = 1.0 / 60.0;
    constexpr double   kRadInDeg = 0.017453292519943295;

    // Проверка препятствий приложения: пол y = 0 (как cast_floor в scene3d.cpp).
    const character::CollisionCast   kFloorCast =
        [](const osg::Vec3d& _from, const osg::Vec3d& _to, double _radius)
        {
            return app::floor_camera_contact(_from, _to, _radius);
        };

    // Персонаж в заданном положении: 2 с шага - любой переход из конфигурации короче.
    character::Character   characterInPose(EUnitMovementStatus _action)
    {
        character::Character character;
        for (int frame = 0; frame < 120; ++frame)
            character.update(kDt, osg::Vec3d(0.0, 0.0, 0.0), character::Gait::walk, _action);
        return character;
    }

    // Третий вид рига после установления (2 с): расстояние от глаз до камеры,
    // высота камеры над полом и скрыто ли тело.
    struct ThirdPerson
    {
        double      distance;       // м, от глаз до камеры
        double      height;         // м, камера над полом y = 0
        bool        hideBody = false;
    };

    ThirdPerson   settleThirdPerson(const character::Character& _character, double _pitchDegrees
                                    , const character::CollisionCast& _cast)
    {
        character::Character character = _character;
        character.head_pitch = _pitchDegrees * kRadInDeg;
        const osg::Matrixd eyes = character.head();

        auto rig = character::CameraRig::create(character::CameraConfig{});
        if (!rig.has_value())
        {
            ADD_FAILURE() << "CameraConfig по умолчанию отклонён";
            return {};
        }

        ThirdPerson result{0.0, 0.0};
        for (int frame = 0; frame < 120; ++frame)
        {
            character::CameraInput input(eyes, character::CollisionCast(_cast));
            input.dt = kDt;
            const character::CameraOutput output = rig->update(input);
            result.distance = (output.pose.getTrans() - eyes.getTrans()).length();
            result.height = output.pose.getTrans().y();
            result.hideBody = output.hide_body;
        }
        return result;
    }
} // namespace

// Зазор над полом - не радиус сферы рига, а kFloorClearance: сфера опускается
// до 0,08 м над полом, а не останавливается за 0,25 м.
TEST(PlayerCamera, FloorClearanceIsSmallerThanRigSphere)
{
    const character::CameraConfig config;
    ASSERT_GT(config.collision_radius, app::kFloorClearance);

    // От глаз стоящего персонажа вертикально вниз, сквозь пол: контакт - когда
    // низ сферы касается пола, путь eye_height - зазор.
    const osg::Vec3d eyes(0.0, character::Character::eye_height, 0.0);
    const osg::Vec3d below(0.0, -3.0, 0.0);
    EXPECT_NEAR(app::floor_camera_contact(eyes, below, config.collision_radius),
                character::Character::eye_height - app::kFloorClearance, 1e-12);

    // Меньший радиус риг сохраняется: зазор - только верхняя граница.
    EXPECT_NEAR(app::floor_camera_contact(eyes, below, 0.03),
                character::Character::eye_height - 0.03, 1e-12);

    // Пол на высоте floor: то же относительно него.
    const osg::Vec3d above(0.0, 2.0 + character::Character::eye_height, 0.0);
    EXPECT_NEAR(app::floor_camera_contact(above, below, config.collision_radius, 2.0),
                character::Character::eye_height - app::kFloorClearance, 1e-12);
}

// Лёжа в третьем виде взгляд вверх не прижимает камеру к голове: до ~6° дистанция
// полная, дальше камера подтягивается плавно и не опускается ниже зазора, тело
// видно ещё при 30°.
TEST(PlayerCamera, ProneThirdPersonKeepsDistanceLookingUp)
{
    const character::Character prone = characterInPose(EUnitMovementStatus::move_prone);

    const ThirdPerson level = settleThirdPerson(prone, 0.0, kFloorCast);
    EXPECT_FALSE(level.hideBody);

    // Небольшой наклон: пол не мешает, дистанция та же, что без наклона.
    const ThirdPerson slight = settleThirdPerson(prone, 6.0, kFloorCast);
    EXPECT_NEAR(slight.distance, level.distance, 1e-9);

    // Подъём взгляда подтягивает камеру - плавно: дистанция падает с наклоном, но
    // при 20° тело далеко за порогом скрытия (0,35 м) и видно ещё при 30°.
    double previous = level.distance;
    const double pitches[] = {10.0, 20.0, 30.0};
    const double atLeast[] = {1.5, 0.55, 0.35};
    for (size_t index = 0; index < std::size(pitches); ++index)
    {
        SCOPED_TRACE(std::format("pitch {} deg", pitches[index]));
        const ThirdPerson view = settleThirdPerson(prone, pitches[index], kFloorCast);

        EXPECT_GT(view.distance, atLeast[index]);
        EXPECT_LT(view.distance, previous);
        EXPECT_GE(view.height, app::kFloorClearance);
        EXPECT_FALSE(view.hideBody);
        previous = view.distance;
    }
}

// Стоя третий вид прежний: при умеренных наклонах вверх пол не мешает камере.
TEST(PlayerCamera, StandingThirdPersonUnchangedByFloorClearance)
{
    const character::Character stand = characterInPose(EUnitMovementStatus::move_stand);
    const ThirdPerson level = settleThirdPerson(stand, 0.0, kFloorCast);
    EXPECT_FALSE(level.hideBody);

    for (const double pitch : {10.0, 20.0, 30.0})
    {
        SCOPED_TRACE(std::format("pitch {} deg", pitch));
        const ThirdPerson view = settleThirdPerson(stand, pitch, kFloorCast);
        EXPECT_NEAR(view.distance, level.distance, 1e-9);
        EXPECT_FALSE(view.hideBody);
    }
}
