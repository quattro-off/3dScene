cmake_minimum_required(VERSION 3.20)

# C нужен для glad/src/gl.c (загрузчик функций OpenGL).
project(scene3d LANGUAGES C CXX)

# --- Опции ---------------------------------------------------------------------
option(SCENE3D_BUILD_TESTS "Build the scene3d_tests console target" ON)
# Плагин персонажа (plugins/character): персонаж с ружьём, решатель камеры и фасад
# Player; цели character_core и character_tests. Приложение подключает плагин и
# реализует цикл игрока (source/scene3d.cpp). OFF - пустая сцена (сетка) с
# орбитальной камерой.
option(SCENE3D_BUILD_CHARACTER "Add the character plugin (player and camera rig) to the scene" ON)

# Executables go directly into build/ (no Debug/Release subfolders), so that
# they can be started from VSCode or by double-clicking the exe.
foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_BINARY_DIR}")
endforeach()

add_subdirectory(osgMath)

# Заголовки osgMath рассчитаны на /W3: безымянные объединения (C4201) и
# скрытие членов класса (C4458) в них штатны. Предупреждения подавляются
# только в единицах трансляции, подключающих <osg/...>, код проекта
# остаётся под полным /W4.
if(MSVC)
    set(OSGMATH_WARNING_FLAGS /wd4201 /wd4458)
endif()

# --- Сторонние библиотеки приложения -------------------------------------------
# Лежат в репозитории. SDL3 - окно, ввод и контекст OpenGL; Dear ImGui - панель;
# glad - функции OpenGL 3.3 Core для собственной отрисовки сцены и персонажа.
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

# --- Плагин персонажа -------------------------------------------------------------
# plugins/character — персонаж с ружьём и решатель камеры (ранее сабмодуль
# github.com/quattro-off/character; вендорен в репозиторий, как плагины ragdoll
# и animation ветки ragdoll_plugin). Ядро character_core: математика позы,
# скалярный решатель, риг камеры, проверка препятствий, персонаж с ружьём,
# фасад Player и модель как данные — не зависит от SDL3, OpenGL и ImGui.
# Математика — osgMath этого проекта (цель должна существовать до плагина).
if(SCENE3D_BUILD_CHARACTER)
    add_library(character_core STATIC
        plugins/character/camera/ScalarTransition.cpp
        plugins/character/camera/CameraRig.cpp
        plugins/character/camera/Collision.cpp
        plugins/character/src/Locomotion.cpp
        plugins/character/src/Character.cpp
        plugins/character/src/WeaponModel.cpp
        plugins/character/src/ModelParts.cpp
        plugins/character/src/Player.cpp
    )

    target_compile_features(character_core PUBLIC cxx_std_23)

    # Открытые заголовки плагина: include/ (character/Player.h, Character.h,
    # Locomotion.h, ModelParts.h, WeaponModel.h, Frame.h, Common/, StdAfx.h)
    # и camera/ (решатель: CameraRig.h, Collision.h, ScalarTransition.h,
    # CameraAngles.h). Только osgMath и стандартная библиотека.
    target_include_directories(character_core PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/character/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/character/camera"
    )

    target_link_libraries(character_core PUBLIC osgMath)

    if(MSVC)
        target_compile_options(character_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()
endif()

# --- Приложение ----------------------------------------------------------------
# Рендерер и цикл игрока - заголовки source/ (glScene.h, sceneRender.h, drawCharacter.h,
# playerCamera.h, playerInput.h, cameraStatus.h), их включает scene3d.cpp.
add_executable(scene3d
    source/scene3d.cpp
)

# Математика — osgMath (Vec3d, Matrixd): заголовки <osg/...>.
target_link_libraries(scene3d PRIVATE
    osgMath
    imgui
    glad
    SDL3::SDL3
)

if(SCENE3D_BUILD_CHARACTER)
    # Макрос включает в scene3d.cpp цикл игрока (ввод SDL3 -> PlayerInput, камера игрока ->
    # матрица вида, отрисовка персонажа); без него в приложении остаётся орбитальная камера.
    target_link_libraries(scene3d PRIVATE character_core)
    target_compile_definitions(scene3d PRIVATE SCENE3D_BUILD_CHARACTER=1)
endif()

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

    # Тесты математики osgMath (дополнения <osg/mathCompat.h>), геометрии рендерера и ввода
    # игрока: без окна, контекста OpenGL и SDL - состояние устройств задаётся напрямую,
    # проверяется только то, что не вызывает функции GL.
    add_executable(scene3d_tests
        tests/testMain.cpp
        tests/testMath.cpp
        tests/testGlScene.cpp
    )

    target_link_libraries(scene3d_tests PRIVATE osgMath glad GTest::gtest)

    target_include_directories(scene3d_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/source"       # glScene.h
    )

    target_compile_features(scene3d_tests PRIVATE cxx_std_23)

    if(SCENE3D_BUILD_CHARACTER)
        # Ввод игрока (source/playerInput.h): SDL3 нужны только заголовки (клавиши и кнопки мыши).
        target_sources(scene3d_tests PRIVATE tests/testPlayerInput.cpp)
        target_link_libraries(scene3d_tests PRIVATE character_core imgui SDL3::Headers)
    endif()

    if(MSVC)
        target_compile_options(scene3d_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    add_test(NAME scene3d_tests COMMAND scene3d_tests)

    if(SCENE3D_BUILD_CHARACTER)
        # Тесты плагина персонажа (plugins/character/tests/): решатель камеры,
        # персонаж, Locomotion, позы модели, оружие, игрок. Каталог решателя
        # нужен тесту ASCII-кодировки (testSourceEncoding.cpp).
        add_executable(character_tests
            plugins/character/tests/testMain.cpp
            plugins/character/tests/testScalarTransition.cpp
            plugins/character/tests/testPoseMath.cpp
            plugins/character/tests/testCameraAngles.cpp
            plugins/character/tests/testCameraRig.cpp
            plugins/character/tests/testArcSide.cpp
            plugins/character/tests/testFreeCamera.cpp
            plugins/character/tests/testFreeCameraMode.cpp
            plugins/character/tests/testPanel.cpp
            plugins/character/tests/testCollision.cpp
            plugins/character/tests/testObstacles.cpp
            plugins/character/tests/testFloorHeight.cpp
            plugins/character/tests/testSourceEncoding.cpp
            plugins/character/tests/testRifle.cpp
            plugins/character/tests/testModelPoses.cpp
            plugins/character/tests/testWeaponModel.cpp
            plugins/character/tests/testPlayer.cpp
            plugins/character/tests/testLocomotion.cpp
        )

        target_link_libraries(character_tests PRIVATE character_core GTest::gtest)

        target_compile_definitions(character_tests PRIVATE
            CHARACTER_CAMERA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/plugins/character/camera")

        if(MSVC)
            target_compile_options(character_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
        endif()

        add_test(NAME character_tests COMMAND character_tests)
    endif()
endif()