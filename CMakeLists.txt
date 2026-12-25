cmake_minimum_required(VERSION 3.20)

# C нужен для glad/src/gl.c (загрузчик функций OpenGL).
project(scene3d LANGUAGES C CXX)

# --- Опции ---------------------------------------------------------------------
option(SCENE3D_BUILD_TESTS "Build the scene3d_tests console target" ON)
# Персонаж и камера: подключить модуль character (сабмодуль, цели character_core и character_tests)
# и цикл игрока в приложении. OFF - проект собирается как раньше, с орбитальной камерой.
option(SCENE3D_BUILD_CHARACTER "Add the character module (player and camera rig) to the scene" ON)

# Executables go directly into build/ (no Debug/Release subfolders), so that
# the relative path "../skeleton.xml" works when started from VSCode or by
# double-clicking the exe.
foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_BINARY_DIR}")
endforeach()

add_subdirectory(osgMath)

# --- Персонаж и камера ---------------------------------------------------------
# Сабмодуль character (github.com/quattro-off/character): персонаж с ружьём, решатель камеры и фасад
# Player, без SDL, OpenGL и ImGui. Математика - osgMath этого проекта (цель должна существовать
# до модуля), поэтому добавляется сразу после него. Цели: character_core и, вместе с тестами
# (CHARACTER_BUILD_TESTS), character_tests.
if(SCENE3D_BUILD_CHARACTER)
    add_subdirectory(character)
endif()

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

# --- Приложение ----------------------------------------------------------------
add_executable(scene3d
    source/scene3d.cpp
)

if(SCENE3D_BUILD_CHARACTER)
    # Макрос включает в scene3d.cpp цикл игрока (ввод SDL3 -> PlayerInput, камера игрока ->
    # матрица вида); без него в приложении остаётся орбитальная камера.
    target_link_libraries(scene3d PRIVATE character_core)
    target_compile_definitions(scene3d PRIVATE SCENE3D_BUILD_CHARACTER=1)
endif()

target_link_libraries(scene3d PRIVATE
    scene3d_core
    imgui
    glad
    SDL3::SDL3
)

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
endif()
