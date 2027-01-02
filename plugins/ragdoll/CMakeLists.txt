# --- Плагин Ragdoll -------------------------------------------------------------
# plugins/ragdoll — физическая подсистема на Jolt Physics (спецификация —
# docs/Ragdoll_Plugin_v1.2.md). Две статические библиотеки: ragdoll_core (ядро:
# интеграция с Jolt, преобразования поз; не зависит от SDL3, OpenGL и ImGui)
# и ragdoll_plugin (точка входа и жизненный цикл). Приложение подключает плагин
# и реализует хост сцены (source/scene/Scene.*). Каталог добавляется корневым
# CMakeLists.txt только при SCENE3D_BUILD_RAGDOLL: без него проект собирается
# как раньше.

include(FetchContent)

# Jolt Physics v5.7.0 — как Google Test: скачивается при первой конфигурации
# и кэшируется в build/_deps. У Jolt нет CMakeLists.txt в корне, точка входа —
# Build/CMakeLists.txt (SOURCE_SUBDIR). Настройки задаются до
# FetchContent_MakeAvailable.
set(DOUBLE_PRECISION ON)                      # положения тел в double; макрос JPH_DOUBLE_PRECISION добавит сам Jolt
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)      # динамический CRT, как у проекта (/MD, /MDd)
set(ENABLE_ALL_WARNINGS OFF)                  # Jolt — сторонний код: без /Wall /WX, как imgui и glad
set(JPH_USE_DX12 OFF)                         # физика только на CPU: без GPU-вычислений Jolt
set(JPH_USE_VK OFF)                           # (DirectX 12, Vulkan, Metal); иначе Jolt линковал бы d3d12
set(JPH_USE_MTL OFF)

FetchContent_Declare(JoltPhysics
    URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.zip
    SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)       # цель Jolt

add_library(ragdoll_core STATIC
    src/ragdollManager.cpp
    src/ragdollInstance.cpp
    src/skeletonAdapter.cpp
    src/skeletonMapping.cpp
    src/poseConverter.cpp
    src/physics/joltMath.cpp
    src/physics/joltPhysicsBackend.cpp
    src/physics/joltWorldBuilder.cpp
    src/physics/joltConstraintFactory.cpp
    src/physics/stabilizationManager.cpp
    src/configuration/ragdollProfileLoader.cpp
)

# Открытые заголовки плагина (include/ragdoll): только osgMath и стандартная
# библиотека. Внутренние заголовки физического ядра (src/physics) — внутри цели.
target_include_directories(ragdoll_core
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# Jolt — закрытая зависимость: его определения JPH_* и /arch:AVX2 нужны для
# компиляции самого ядра (заголовки Jolt) и не переходят в остальные цели проекта.
target_link_libraries(ragdoll_core
    PUBLIC scene3d_core
    PRIVATE Jolt
)

add_library(ragdoll_plugin STATIC
    src/ragdollPlugin.cpp
)

target_link_libraries(ragdoll_plugin
    PUBLIC ragdoll_core
)

if(MSVC)
    target_compile_options(ragdoll_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    target_compile_options(ragdoll_plugin PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()

# --- Тесты ---------------------------------------------------------------------
if(SCENE3D_BUILD_TESTS)
    # Тесты плагина Ragdoll: пути к скелету и к профилю передаются аргументами,
    # как путь к скелету у scene3d_tests.
    add_executable(ragdoll_tests
        tests/testMain.cpp
        tests/testRagdoll.cpp
        tests/testRagdollManager.cpp
        tests/testPoseConverter.cpp
        tests/testSkeletonMapping.cpp
        tests/testSkeletonAdapter.cpp
        tests/testProfileLoader.cpp
        tests/testProfileLoaderJson.cpp
        tests/testPhysicsBackend.cpp
        tests/testConstraintFactory.cpp
    )

    # Jolt подключается к тестам напрямую: их часть компилирует внутренний
    # заголовок физического ядра, а с ним — заголовки Jolt и его определения.
    target_link_libraries(ragdoll_tests PRIVATE ragdoll_plugin Jolt GTest::gtest)

    # Unit-тесты физического ядра (спецификация § 21.1) подключают его внутренний
    # заголовок physics/joltPhysicsBackend.h.
    target_include_directories(ragdoll_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src")

    if(MSVC)
        target_compile_options(ragdoll_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    add_test(NAME ragdoll_tests COMMAND ragdoll_tests
        "${PROJECT_SOURCE_DIR}/animations/skeleton.xml"
        "${CMAKE_CURRENT_SOURCE_DIR}/profiles/typeV_human.xml"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")

    # Нагрузочные тесты (спецификация § 21.4): 1, 10, 50, 100, 250 и 500
    # экземпляров. Отдельный исполняемый файл, в обязательный прогон CTest не
    # входит; в CTest включается опцией SCENE3D_CTEST_LOAD_TESTS (Release).
    add_executable(ragdoll_load_tests
        tests/testMain.cpp
        tests/testLoad.cpp
        tests/processMemory.cpp
    )

    target_link_libraries(ragdoll_load_tests PRIVATE ragdoll_plugin GTest::gtest)

    if(MSVC)
        target_compile_options(ragdoll_load_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    if(SCENE3D_CTEST_LOAD_TESTS)
        add_test(NAME ragdoll_load_tests COMMAND ragdoll_load_tests
            "${PROJECT_SOURCE_DIR}/animations/skeleton.xml"
            "${CMAKE_CURRENT_SOURCE_DIR}/profiles/typeV_human.xml"
            WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
    endif()
endif()
