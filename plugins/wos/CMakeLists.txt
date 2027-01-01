# --- Система объектов мира (WOS) ---------------------------------------------------
# plugins/wos — ядро World Object System (ТЗ — docs/Character/World_Object_System_*.md):
# объекты мира (Character, Physical/Static/Structural Asset), устойчивые ObjectID,
# реестр, фабрика, жизненный цикл, DamageSystem, режимы сцены Edit / Simulation /
# Pause, SimulationBaseline и Scene File (XML). Статическая библиотека wos_core с
# открытыми заголовками (include/wos): только osgMath, tinyxml2 (через scene3d_core)
# и стандартная библиотека — без SDL3, OpenGL, ImGui и Jolt Physics (Classes § 12.11).
# Физика тел ассетов, GUI и интеграция с scene::Scene — следующие шаги.
add_library(wos_core STATIC
    src/wosTypes.cpp
    src/Transform.cpp
    src/Components.cpp
    src/Controller.cpp
    src/WorldObject.cpp
    src/SceneState.cpp
    src/ObjectRegistry.cpp
    src/ObjectFactory.cpp
    src/ObjectLifecycle.cpp
    src/DamageSystem.cpp
    src/SceneFile.cpp
    src/World.cpp
)

target_link_libraries(wos_core PUBLIC scene3d_core)

target_include_directories(wos_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

if(MSVC)
    target_compile_options(wos_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()

# --- Тесты ---------------------------------------------------------------------
if(SCENE3D_BUILD_TESTS)
    # Тесты ядра WOS (plugins/wos/tests/): Transform, реестр и фабрика,
    # контроллеры, DamageSystem, режимы сцены и baseline, фиксированный шаг,
    # Scene File. Только wos_core и Google Test — без путей к данным.
    add_executable(wos_tests
        tests/testMain.cpp
        tests/testTransform.cpp
        tests/testRegistryAndFactory.cpp
        tests/testControllers.cpp
        tests/testDamageSystem.cpp
        tests/testWorldModes.cpp
        tests/testSceneFile.cpp
    )

    target_link_libraries(wos_tests PRIVATE wos_core GTest::gtest)

    if(MSVC)
        target_compile_options(wos_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    add_test(NAME wos_tests COMMAND wos_tests
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
