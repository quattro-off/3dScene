# --- Плагин персонажа -------------------------------------------------------------
# plugins/character — персонаж с ружьём и решатель камеры (ранее сабмодуль
# github.com/quattro-off/character; вендорен в репозиторий, как плагины ragdoll
# и animation). Ядро character_core: математика позы, скалярный решатель,
# риг камеры, проверка препятствий, персонаж с ружьём, фасад Player и модель
# как данные — не зависит от SDL3, OpenGL и ImGui. Математика — osgMath этого
# проекта (цель должна существовать до плагина).
add_library(character_core STATIC
    camera/ScalarTransition.cpp
    camera/CameraRig.cpp
    camera/Collision.cpp
    src/Locomotion.cpp
    src/Character.cpp
    src/WeaponModel.cpp
    src/ModelParts.cpp
    src/Player.cpp
)

target_compile_features(character_core PUBLIC cxx_std_23)

# Открытые заголовки плагина: include/ (character/Player.h, Character.h,
# Locomotion.h, ModelParts.h, WeaponModel.h, Frame.h, Common/, StdAfx.h)
# и camera/ (решатель: CameraRig.h, Collision.h, ScalarTransition.h,
# CameraAngles.h). Только osgMath и стандартная библиотека.
target_include_directories(character_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/camera"
)

target_link_libraries(character_core PUBLIC osgMath)

if(MSVC)
    target_compile_options(character_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()

# --- Тесты ---------------------------------------------------------------------
if(SCENE3D_BUILD_TESTS)
    # Тесты плагина персонажа (plugins/character/tests/): решатель камеры,
    # персонаж, Locomotion, позы модели, оружие, игрок. Каталог решателя
    # нужен тесту ASCII-кодировки (testSourceEncoding.cpp).
    add_executable(character_tests
        tests/testMain.cpp
        tests/testScalarTransition.cpp
        tests/testPoseMath.cpp
        tests/testCameraAngles.cpp
        tests/testCameraRig.cpp
        tests/testArcSide.cpp
        tests/testFreeCamera.cpp
        tests/testFreeCameraMode.cpp
        tests/testPanel.cpp
        tests/testCollision.cpp
        tests/testObstacles.cpp
        tests/testFloorHeight.cpp
        tests/testSourceEncoding.cpp
        tests/testRifle.cpp
        tests/testModelPoses.cpp
        tests/testWeaponModel.cpp
        tests/testPlayer.cpp
        tests/testLocomotion.cpp
    )

    target_link_libraries(character_tests PRIVATE character_core GTest::gtest)

    target_compile_definitions(character_tests PRIVATE
        CHARACTER_CAMERA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/camera")

    if(MSVC)
        target_compile_options(character_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    add_test(NAME character_tests COMMAND character_tests
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
