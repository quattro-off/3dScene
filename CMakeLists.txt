cmake_minimum_required(VERSION 3.20)

# C нужен для glad/src/gl.c (загрузчик функций OpenGL).
project(scene3d LANGUAGES C CXX)

# --- Опции ---------------------------------------------------------------------
option(SCENE3D_BUILD_TESTS "Build the scene3d_tests console target" ON)
option(SCENE3D_BUILD_RAGDOLL "Build the ragdoll plugin targets (ragdoll_core, ragdoll_plugin, ragdoll_tests)" ON)
option(SCENE3D_BUILD_ANIMATION "Build the animation subsystem (animation_core) and the Animation editor tab" ON)
# Плагин персонажа (plugins/character): персонаж с ружьём, решатель камеры и фасад
# Player; цели character_core и character_tests. С ним (и при SCENE3D_BUILD_WOS)
# собирается второй исполняемый файл scene3d_editor - редактор World Object
# System (source/scene3d_editor.cpp): игрок в нём - персонаж плагина. OFF - только
# scene3d: сцена скелета с орбитальной камерой.
option(SCENE3D_BUILD_CHARACTER "Build the character plugin; with SCENE3D_BUILD_WOS also the scene3d_editor WOS editor app" ON)
# Система объектов мира (plugins/wos): wos_core, wos_tests и редактор
# scene3d_editor (GUI WOS, файлы сцен scenes/).
option(SCENE3D_BUILD_WOS "Build the World Object System core (wos_core), its tests and the scene3d_editor WOS editor app" ON)
option(SCENE3D_CTEST_LOAD_TESTS "Register ragdoll_load_tests (500 instances, Release only) in CTest; run manually otherwise" OFF)

# Executables go directly into build/ (no Debug/Release subfolders), so that
# the relative path "../animations/skeleton.xml" works when started from VSCode
# or by double-clicking the exe.
foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_BINARY_DIR}")
endforeach()

# Заголовки osgMath рассчитаны на /W3: безымянные объединения (C4201) и
# скрытие членов класса (C4458) в них штатны. Предупреждения подавляются
# только в единицах трансляции, подключающих <osg/...>, код проекта
# остаётся под полным /W4. Переменная задаётся здесь, до add_subdirectory:
# цели во всех каталогах ниже добавляют её к своим /W4 /permissive- /utf-8.
if(MSVC)
    set(OSGMATH_WARNING_FLAGS /wd4201 /wd4458)
endif()

# --- Сторонние библиотеки приложения -------------------------------------------
# Лежат в репозитории. SDL3 - окно, ввод и контекст OpenGL; Dear ImGui - панель;
# glad - функции OpenGL 3.3 Core для собственной отрисовки скелета. ImGui и glad
# собираются отдельными целями из своих каталогов (imgui/CMakeLists.txt,
# glad/CMakeLists.txt) без /W4: предупреждения стороннего кода не смешиваются
# с предупреждениями собственного.

# Пакет SDL3 из SDL3-devel-3.4.22-VC.zip (динамическая библиотека). Нужен цели
# imgui (заголовки SDL3::Headers) и приложениям (source/), поэтому ищется в
# корне, до add_subdirectory.
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/SDL3")
find_package(SDL3 CONFIG REQUIRED)

# --- Google Test ---------------------------------------------------------------
# Тесты описаны вместе с целями, которые проверяют (plugins/*/CMakeLists.txt,
# tests/CMakeLists.txt), поэтому Google Test подключается здесь, до каталогов.
# Релиз v1.18.0 скачивается при первой конфигурации и кэшируется в build/_deps;
# после чистой сборки сеть нужен один раз.
if(SCENE3D_BUILD_TESTS)
    enable_testing()

    include(FetchContent)
    set(gtest_force_shared_crt ON CACHE INTERNAL "" FORCE)   # тот же рантайм, что у проекта (/MDd, /MD)
    set(BUILD_GMOCK OFF CACHE INTERNAL "" FORCE)
    set(INSTALL_GTEST OFF CACHE INTERNAL "" FORCE)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.zip
    )
    FetchContent_MakeAvailable(googletest)

    # Тесты запускаются из build/ (WORKING_DIRECTORY у add_test): пути к данным
    # по умолчанию в testMain.cpp (../animations/skeleton.xml) относительны
    # этого каталога.
endif()

# --- Библиотеки и приложения ---------------------------------------------------
# Каждая цель описана в CMakeLists.txt своего каталога: библиотека, а у плагинов
# и tests/ - ещё и её тесты (при SCENE3D_BUILD_TESTS). Порядок - по
# зависимостям: библиотека добавляется до целей, которые её подключают.

# Математика (osg/): Vec3d, Quatd, Matrixd - общая для всех целей.
add_subdirectory(osgMath)

# Ядро (core/): скелет, его прямая кинематика, XML-парсер.
add_subdirectory(core)

add_subdirectory(imgui)
add_subdirectory(glad)

# Плагины.
if(SCENE3D_BUILD_RAGDOLL)
    add_subdirectory(plugins/ragdoll)        # физика на Jolt Physics: ragdoll_core, ragdoll_plugin
endif()

if(SCENE3D_BUILD_ANIMATION)
    add_subdirectory(plugins/animation)      # источник позы скелета: animation_core
endif()

if(SCENE3D_BUILD_CHARACTER)
    add_subdirectory(plugins/character)      # персонаж и его камера: character_core
endif()

if(SCENE3D_BUILD_WOS)
    add_subdirectory(plugins/wos)            # система объектов мира: wos_core
endif()

# Приложения scene3d и scene3d_editor (второе - при SCENE3D_BUILD_CHARACTER).
add_subdirectory(source)

# Тесты вне каталогов библиотек: scene3d_tests и gui_tests.
if(SCENE3D_BUILD_TESTS)
    add_subdirectory(tests)
endif()
