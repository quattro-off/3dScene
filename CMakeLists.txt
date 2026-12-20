cmake_minimum_required(VERSION 3.20)

# C нужен для glad/src/gl.c (загрузчик функций OpenGL).
project(scene3d LANGUAGES C CXX)

# --- Опции ---------------------------------------------------------------------
option(SCENE3D_BUILD_TESTS "Build the scene3d_tests console target" ON)
option(SCENE3D_BUILD_RAGDOLL "Build the ragdoll plugin targets (ragdoll_core, ragdoll_plugin, ragdoll_tests)" ON)

# Executables go directly into build/ (no Debug/Release subfolders), so that
# the relative path "../skeleton.xml" works when started from VSCode or by
# double-clicking the exe.
foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_BINARY_DIR}")
endforeach()

add_subdirectory(osgMath)

# --- Ядро: скелет, его прямая кинематика и математика (без GUI) ------------------
add_library(scene3d_core STATIC
    source/skeleton.cpp
    source/tinyxml2.cpp
)

target_compile_features(scene3d_core PUBLIC cxx_std_23)

# Математика — osgMath (Vec3d, Quatd, Matrixd): заголовки <osg/...>.
target_link_libraries(scene3d_core PUBLIC osgMath)

target_include_directories(scene3d_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"              # контейнеры ed/ (ed/string.h, ed/vector.h, ...)
    "${CMAKE_CURRENT_SOURCE_DIR}/source"       # bone.h, skeleton.h, chainPosition.h, mathCompat.h, tinyxml2.h
)

# Заголовки osgMath рассчитаны на /W3: безымянные объединения (C4201) и
# скрытие членов класса (C4458) в них штатны. Предупреждения подавляются
# только в единицах трансляции, подключающих <osg/...>, код проекта
# остаётся под полным /W4.
if(MSVC)
    set(OSGMATH_WARNING_FLAGS /wd4201 /wd4458)
endif()

if(MSVC)
    # Флаги, соответствующие прежнему tasks.json (/EHsc добавляется CMake автоматически)
    target_compile_options(scene3d_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()

# --- Сторонние библиотеки приложения -------------------------------------------
# Лежат в репозитории. SDL3 - окно, ввод и контекст OpenGL; Dear ImGui - панель;
# glad - функции OpenGL 3.3 Core для собственной отрисовки скелета.
# Каждая собирается отдельной целью без /W4: предупреждения стороннего кода
# не смешиваются с предупреждениями собственного.

# Пакет SDL3 из SDL3-devel-3.4.22-VC.zip (динамическая библиотека).
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/SDL3")
find_package(SDL3 CONFIG REQUIRED)

add_library(imgui STATIC
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_tables.cpp
    imgui/imgui_widgets.cpp
    imgui/backends/imgui_impl_sdl3.cpp
    imgui/backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends"
)

target_link_libraries(imgui PUBLIC SDL3::Headers)

# Загрузчик OpenGL 3.3 Core, получен glad 2.0.8 (генерация описана в README).
add_library(glad STATIC
    glad/src/gl.c
)

target_include_directories(glad PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/glad/include"
)

if(MSVC)
    # Исходники ImGui в UTF-8: без /utf-8 MSVC читает их в кодовой странице системы.
    target_compile_options(imgui PRIVATE /utf-8)
endif()

# --- Плагин Ragdoll -------------------------------------------------------------
# plugins/ragdoll — физическая подсистема на Jolt Physics (спецификация —
# docs/Ragdoll_Plugin_v1.2.md). Две статические библиотеки: ragdoll_core (ядро:
# интеграция с Jolt, преобразования поз; не зависит от SDL3, OpenGL и ImGui)
# и ragdoll_plugin (точка входа и жизненный цикл). Приложение подключает плагин
# и реализует хост сцены (source/scene/Scene.*). При SCENE3D_BUILD_RAGDOLL=OFF
# проект собирается как раньше.

if(SCENE3D_BUILD_RAGDOLL)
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
        plugins/ragdoll/src/ragdollManager.cpp
        plugins/ragdoll/src/ragdollInstance.cpp
        plugins/ragdoll/src/skeletonAdapter.cpp
        plugins/ragdoll/src/skeletonMapping.cpp
        plugins/ragdoll/src/poseConverter.cpp
        plugins/ragdoll/src/physics/joltMath.cpp
        plugins/ragdoll/src/physics/joltPhysicsBackend.cpp
        plugins/ragdoll/src/physics/joltWorldBuilder.cpp
        plugins/ragdoll/src/physics/joltConstraintFactory.cpp
        plugins/ragdoll/src/physics/stabilizationManager.cpp
        plugins/ragdoll/src/configuration/ragdollProfileLoader.cpp
    )

    # Открытые заголовки плагина (include/ragdoll): только osgMath и стандартная
    # библиотека. Внутренние заголовки физического ядра (src/physics) — внутри цели.
    target_include_directories(ragdoll_core
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/include"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/src"
    )

    # Jolt — закрытая зависимость: его определения JPH_* и /arch:AVX2 нужны для
    # компиляции самого ядра (заголовки Jolt) и не переходят в остальные цели проекта.
    target_link_libraries(ragdoll_core
        PUBLIC scene3d_core
        PRIVATE Jolt
    )

    add_library(ragdoll_plugin STATIC
        plugins/ragdoll/src/ragdollPlugin.cpp
    )

    target_link_libraries(ragdoll_plugin
        PUBLIC ragdoll_core
    )

    if(MSVC)
        target_compile_options(ragdoll_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
        target_compile_options(ragdoll_plugin PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()
endif()

# --- Приложение ----------------------------------------------------------------
# source/scene/Scene.cpp — хост сцены: скелеты, плагин Ragdoll, стадия update(deltaTime).
add_executable(scene3d
    source/scene3d.cpp
    source/scene/Scene.cpp
)

target_link_libraries(scene3d PRIVATE
    scene3d_core
    imgui
    glad
    SDL3::SDL3
)

if(SCENE3D_BUILD_RAGDOLL)
    # Макрос включает в scene/Scene.h реализацию ragdoll::IRagdollScene; без него
    # хост остаётся только владельцем скелетов.
    target_link_libraries(scene3d PRIVATE ragdoll_plugin)
    target_compile_definitions(scene3d PRIVATE SCENE3D_BUILD_RAGDOLL=1)
endif()

target_include_directories(scene3d PRIVATE
                     "${CMAKE_CURRENT_SOURCE_DIR}"
)

if(MSVC)
    target_compile_options(scene3d PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()

# SDL3.dll и шрифт панели (Roboto Medium, latin + кириллица) нужны рядом с exe.
add_custom_command(TARGET scene3d POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/SDL3/lib/x64/SDL3.dll"
            "$<TARGET_FILE_DIR:scene3d>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/imgui/misc/fonts/Roboto-Medium.ttf"
            "$<TARGET_FILE_DIR:scene3d>"
    COMMENT "Copying SDL3.dll and the panel font"
)

# --- Тесты ---------------------------------------------------------------------
if(SCENE3D_BUILD_TESTS)
    enable_testing()

    # Google Test: релиз v1.18.0 скачивается при первой конфигурации и
    # кэшируется в build/_deps; после чистой сборки сеть нужна один раз.
    include(FetchContent)
    set(gtest_force_shared_crt ON CACHE INTERNAL "" FORCE)   # тот же рантайм, что у проекта (/MDd, /MD)
    set(BUILD_GMOCK OFF CACHE INTERNAL "" FORCE)
    set(INSTALL_GTEST OFF CACHE INTERNAL "" FORCE)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.zip
    )
    FetchContent_MakeAvailable(googletest)

    add_executable(scene3d_tests
        tests/testMain.cpp
        tests/testMath.cpp
        tests/testLoader.cpp
    )

    target_link_libraries(scene3d_tests PRIVATE scene3d_core GTest::gtest)

    if(MSVC)
        target_compile_options(scene3d_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    add_test(NAME scene3d_tests COMMAND scene3d_tests "${CMAKE_CURRENT_SOURCE_DIR}/skeleton.xml")

    if(SCENE3D_BUILD_RAGDOLL)
        # Тесты плагина Ragdoll: путь к скелету передаётся аргументом, как у scene3d_tests.
        add_executable(ragdoll_tests
            plugins/ragdoll/tests/testMain.cpp
            plugins/ragdoll/tests/testRagdoll.cpp
        )

        target_link_libraries(ragdoll_tests PRIVATE ragdoll_plugin GTest::gtest)

        if(MSVC)
            target_compile_options(ragdoll_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
        endif()

        add_test(NAME ragdoll_tests COMMAND ragdoll_tests "${CMAKE_CURRENT_SOURCE_DIR}/skeleton.xml")
    endif()
endif()
