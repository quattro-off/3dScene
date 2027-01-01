cmake_minimum_required(VERSION 3.20)

# C нужен для glad/src/gl.c (загрузчик функций OpenGL).
project(scene3d LANGUAGES C CXX)

# --- Опции ---------------------------------------------------------------------
option(SCENE3D_BUILD_TESTS "Build the scene3d_tests console target" ON)
option(SCENE3D_BUILD_RAGDOLL "Build the ragdoll plugin targets (ragdoll_core, ragdoll_plugin, ragdoll_tests)" ON)
option(SCENE3D_BUILD_ANIMATION "Build the animation subsystem (animation_core) and the Animation editor tab" ON)
# Плагин персонажа (plugins/character): персонаж с ружьём, решатель камеры и фасад
# Player; цели character_core и character_tests. С ним собирается второй
# исполняемый файл scene3d_editor - та же сцена в игровом режиме (цикл игрока,
# source/scene3d_editor.cpp). OFF - только scene3d: сцена скелета с орбитальной
# камерой.
option(SCENE3D_BUILD_CHARACTER "Build the character plugin and the scene3d_editor game-mode app" ON)
option(SCENE3D_CTEST_LOAD_TESTS "Register ragdoll_load_tests (500 instances, Release only) in CTest; run manually otherwise" OFF)

# Executables go directly into build/ (no Debug/Release subfolders), so that
# the relative path "../animations/skeleton.xml" works when started from VSCode
# or by double-clicking the exe.
foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_BINARY_DIR}")
endforeach()

add_subdirectory(osgMath)

# --- Ядро: скелет, его прямая кинематика и математика (без GUI) ------------------
add_library(scene3d_core STATIC
    core/skeleton.cpp
    core/tinyxml2.cpp
)

target_compile_features(scene3d_core PUBLIC cxx_std_23)

# Математика — osgMath (Vec3d, Quatd, Matrixd): заголовки <osg/...>.
target_link_libraries(scene3d_core PUBLIC osgMath)

target_include_directories(scene3d_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"              # контейнеры ed/ (ed/string.h, ed/vector.h, ...)
    "${CMAKE_CURRENT_SOURCE_DIR}/core"         # bone.h, skeleton.h, chainPosition.h, tinyxml2.h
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

# --- Подсистема анимации -------------------------------------------------------
# plugins/animation — источник позы скелета (спецификация —
# docs/Animation_Plugin_v1.0.md). Статическая библиотека animation_core с
# открытыми заголовками. Реализованы загрузка скелета (anim::loadSkeleton),
# загрузчик клипов *.anim на Assimp (anim::loadAnimationClip, стадия А) и
# транспорт плеера; поза по трекам и запись поз — заглушки с TODO. Не зависит
# от ImGui, OpenGL и Jolt. AnimationSource принимает SkeletonAdapter плагина
# Ragdoll, поэтому хост создаёт источник только вместе с ним. Сам разбор файла
# скелета живёт в ядре (skel::loadSkeletonFile): без этой подсистемы скелет
# загружает вкладка Ragdoll, а вкладка Animation рисуется заглушкой.
if(SCENE3D_BUILD_ANIMATION)
    include(FetchContent)

    # Assimp (Open Asset Import Library) v6.0.6 читает файлы клипов *.anim —
    # бинарный дамп сцены Assimp (спецификация Animation v1.0 § 2.1, § 3.3).
    # Скачивается при первой конфигурации и кэшируется в build/_deps, как Jolt
    # Physics и Google Test. Значения по умолчанию Assimp проекту не подходят:
    # он собирается разделяемой библиотекой, со своим набором тестов и с /WX.
    # Настройки задаются до FetchContent_MakeAvailable (обычные переменные:
    # option() в дереве Assimp их не переопределяет).
    set(BUILD_SHARED_LIBS OFF)                      # статическая библиотека, как остальные зависимости
    set(USE_STATIC_CRT OFF)                         # динамический CRT, как у проекта (/MD, /MDd)
    set(ASSIMP_BUILD_TESTS OFF)                     # тесты Assimp не собираются
    set(ASSIMP_INSTALL OFF)                         # используется внутри проекта, без установки
    set(ASSIMP_WARNINGS_AS_ERRORS OFF)              # сторонний код: без /WX, как imgui и glad
    set(ASSIMP_INJECT_DEBUG_POSTFIX OFF)
    set(ASSIMP_NO_EXPORT ON)                        # экспорт не нужен, только чтение
    set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF)  # из импортёров нужен только assbin (§ 3.3)
    set(ASSIMP_BUILD_ASSBIN_IMPORTER ON)

    FetchContent_Declare(assimp
        URL https://github.com/assimp/assimp/archive/refs/tags/v6.0.6.zip
    )
    FetchContent_MakeAvailable(assimp)              # цель assimp::assimp

    add_library(animation_core STATIC
        plugins/animation/src/animationSkeleton.cpp
        plugins/animation/src/animationLoader.cpp
        plugins/animation/src/animationBlend.cpp
        plugins/animation/src/luaTable.cpp
        plugins/animation/src/animationPlayer.cpp
        plugins/animation/src/animationSource.cpp
    )

    # Assimp — закрытая зависимость: его заголовки нужны только
    # animationLoader.cpp (§ 4.2) и не переходят в цели приложения.
    target_link_libraries(animation_core
        PUBLIC scene3d_core
        PRIVATE assimp::assimp
    )

    target_include_directories(animation_core PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/animation/include"
    )

    # SkeletonAdapter — только заголовочный интерфейс (абстрактный класс):
    # ссылки в AnimationSource не требуют линковки ragdoll_core.
    target_include_directories(animation_core PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/include"
    )

    if(MSVC)
        target_compile_options(animation_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()
endif()

# --- Плагин персонажа -------------------------------------------------------------
# plugins/character — персонаж с ружьём и решатель камеры (ранее сабмодуль
# github.com/quattro-off/character; вендорен в репозиторий, как плагины ragdoll
# и animation). Ядро character_core: математика позы, скалярный решатель,
# риг камеры, проверка препятствий, персонаж с ружьём, фасад Player и модель
# как данные — не зависит от SDL3, OpenGL и ImGui. Математика — osgMath этого
# проекта (цель должна существовать до плагина).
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
# Оба исполняемых файла стоят на одной сцене - хост source/scene/Scene.cpp: скелеты,
# плагин Ragdoll, стадия update(deltaTime) - и собираются одной функцией:
#   scene3d        - сцена скелета: док-панель редактора (вкладки Animation и
#                    Ragdoll) и орбитальная камера;
#   scene3d_editor - та же сцена в игровом режиме: цикл игрока (персонаж плагина
#                    character и его камера, source/scene3d_editor.cpp). Цель
#                    добавляется при SCENE3D_BUILD_CHARACTER.
# Исходник main - source/<target>.cpp.
function(scene3d_add_app target)
    add_executable(${target}
        source/${target}.cpp
        source/scene/Scene.cpp
    )

    target_link_libraries(${target} PRIVATE
        scene3d_core
        imgui
        glad
        SDL3::SDL3
    )

    target_include_directories(${target} PRIVATE
                     "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    if(SCENE3D_BUILD_RAGDOLL OR SCENE3D_BUILD_ANIMATION)
        # Док-панель редактора (source/editorPanel.cpp, source/editorDock.cpp): общие
        # окно, вкладки Animation/Ragdoll и отрисовка скелета с отладкой Ragdoll;
        # только при собранной хотя бы одной подсистеме.
        target_sources(${target} PRIVATE source/editorPanel.cpp source/editorDock.cpp)
    endif()

    if(SCENE3D_BUILD_RAGDOLL)
        # Макрос включает в scene/Scene.h реализацию ragdoll::IRagdollScene; без него
        # хост остаётся только владельцем скелетов.
        target_link_libraries(${target} PRIVATE ragdoll_plugin)
        target_compile_definitions(${target} PRIVATE SCENE3D_BUILD_RAGDOLL=1)
        # Панель вкладки Ragdoll и отладочная отрисовка (source/ragdollPanel.cpp,
        # source/ragdollDebugDraw.h): только при собранном плагине.
        target_sources(${target} PRIVATE source/ragdollPanel.cpp)
    endif()

    if(SCENE3D_BUILD_ANIMATION)
        # Макрос включает в scene/Scene.h владение AnimationSource; вкладка
        # Animation (source/animationPanel.cpp) — только при собранной подсистеме.
        target_link_libraries(${target} PRIVATE animation_core)
        target_compile_definitions(${target} PRIVATE SCENE3D_BUILD_ANIMATION=1)
        target_sources(${target} PRIVATE source/animationPanel.cpp)
    endif()

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()
endfunction()

scene3d_add_app(scene3d)

if(SCENE3D_BUILD_CHARACTER)
    scene3d_add_app(scene3d_editor)
    # Плагин персонажа: цикл игрока (ввод SDL3 -> PlayerInput, камера игрока ->
    # матрица вида, отрисовка персонажа).
    target_link_libraries(scene3d_editor PRIVATE character_core)

    # SDL3.dll и шрифт копируются после сборки scene3d; зависимость ставит
    # scene3d_editor после него - копии идут последовательно (без гонки при
    # параллельной сборке), а сборка одного scene3d_editor приносит и SDL3.dll.
    add_dependencies(scene3d_editor scene3d)
endif()

# SDL3.dll и шрифт панели (Roboto Medium, latin + кириллица) нужны рядом с exe;
# оба исполняемых файла лежат в одном каталоге build/.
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

    # Тесты математики osgMath (дополнения <osg/mathCompat.h>), загрузчика скелета,
    # геометрии рендерера, ввода игрока и препятствий для его камеры: без окна,
    # контекста OpenGL и SDL - состояние устройств задаётся напрямую, проверяется
    # только то, что не вызывает функции GL.
    add_executable(scene3d_tests
        tests/testMain.cpp
        tests/testMath.cpp
        tests/testLoader.cpp
    )

    target_link_libraries(scene3d_tests PRIVATE scene3d_core glad GTest::gtest)

    target_include_directories(scene3d_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/source"       # glScene.h
    )

    target_compile_features(scene3d_tests PRIVATE cxx_std_23)

    if(SCENE3D_BUILD_CHARACTER)
        # Геометрия рендерера (tests/testGlScene.cpp), ввод игрока
        # (source/playerInput.h, tests/testPlayerInput.cpp) и препятствия для
        # камеры (source/playerCamera.h, tests/testPlayerCamera.cpp): SDL3 нужны
        # только заголовки (клавиши и кнопки мыши).
        target_sources(scene3d_tests PRIVATE tests/testGlScene.cpp tests/testPlayerInput.cpp
                       tests/testPlayerCamera.cpp)
        target_link_libraries(scene3d_tests PRIVATE character_core imgui SDL3::Headers)
    endif()

    if(MSVC)
        target_compile_options(scene3d_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    add_test(NAME scene3d_tests COMMAND scene3d_tests "${CMAKE_CURRENT_SOURCE_DIR}/animations/skeleton.xml")

    if(SCENE3D_BUILD_RAGDOLL)
        # Тесты плагина Ragdoll: пути к скелету и к профилю передаются аргументами,
        # как путь к скелету у scene3d_tests.
        add_executable(ragdoll_tests
            plugins/ragdoll/tests/testMain.cpp
            plugins/ragdoll/tests/testRagdoll.cpp
            plugins/ragdoll/tests/testRagdollManager.cpp
            plugins/ragdoll/tests/testPoseConverter.cpp
            plugins/ragdoll/tests/testSkeletonMapping.cpp
            plugins/ragdoll/tests/testSkeletonAdapter.cpp
            plugins/ragdoll/tests/testProfileLoader.cpp
            plugins/ragdoll/tests/testPhysicsBackend.cpp
            plugins/ragdoll/tests/testConstraintFactory.cpp
        )

        # Jolt подключается к тестам напрямую: их часть компилирует внутренний
        # заголовок физического ядра, а с ним — заголовки Jolt и его определения.
        target_link_libraries(ragdoll_tests PRIVATE ragdoll_plugin Jolt GTest::gtest)

        # Unit-тесты физического ядра (спецификация § 21.1) подключают его внутренний
        # заголовок physics/joltPhysicsBackend.h.
        target_include_directories(ragdoll_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/src")

        if(MSVC)
            target_compile_options(ragdoll_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
        endif()

        add_test(NAME ragdoll_tests COMMAND ragdoll_tests
            "${CMAKE_CURRENT_SOURCE_DIR}/animations/skeleton.xml"
            "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/profiles/typeV_human.xml")

        # Нагрузочные тесты (спецификация § 21.4): 1, 10, 50, 100, 250 и 500
        # экземпляров. Отдельный исполняемый файл, в обязательный прогон CTest не
        # входит; в CTest включается опцией SCENE3D_CTEST_LOAD_TESTS (Release).
        add_executable(ragdoll_load_tests
            plugins/ragdoll/tests/testMain.cpp
            plugins/ragdoll/tests/testLoad.cpp
            plugins/ragdoll/tests/processMemory.cpp
        )

        target_link_libraries(ragdoll_load_tests PRIVATE ragdoll_plugin GTest::gtest)

        if(MSVC)
            target_compile_options(ragdoll_load_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
        endif()

        if(SCENE3D_CTEST_LOAD_TESTS)
            add_test(NAME ragdoll_load_tests COMMAND ragdoll_load_tests
                "${CMAKE_CURRENT_SOURCE_DIR}/animations/skeleton.xml"
                "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/profiles/typeV_human.xml")
        endif()
    endif()

    if(SCENE3D_BUILD_ANIMATION)
        # Тесты подсистемы анимации (спецификация Animation v1.0 § 6): загрузка
        # скелета, транспорт плеера, bind-поза, загрузчик клипов на Assimp
        # (реальные клипы каталога и синтетические assbin-файлы) и загрузчик
        # бленд-спейсов из *.lua (реальный файл и синтетические). Шпион-адаптер
        # (testUtils.h) построен на заголовочном интерфейсе плагина
        # Ragdoll --- линковка ragdoll_core не требуется.
        add_executable(animation_tests
            plugins/animation/tests/testMain.cpp
            plugins/animation/tests/testAnimationSkeleton.cpp
            plugins/animation/tests/testAnimationTemplate.cpp
            plugins/animation/tests/testAnimationLoader.cpp
            plugins/animation/tests/testAnimationBlend.cpp
        )

        # Assimp подключается к тестам напрямую, как Jolt к ragdoll_tests: тест
        # сборки импортёра assbin вызывает Assimp::Importer (заголовки Assimp).
        target_link_libraries(animation_tests PRIVATE animation_core assimp::assimp GTest::gtest)

        # SkeletonAdapter — только заголовочный интерфейс (абстрактный класс):
        # шпион-адаптеру линковка ragdoll_core не нужна.
        target_include_directories(animation_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/include")

        if(MSVC)
            target_compile_options(animation_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
        endif()

        # Пути к скелету, тестовому клипу и бленд-спейсу --- аргументами, как
        # путь к скелету у scene3d_tests. Файлы --- каталог данных animations/
        # (§ 2); переданные аргументами, они проверяются на месте: исчезнувший
        # эталонный файл --- ошибка набора тестов, а не пропущенные тесты.
        add_test(NAME animation_tests COMMAND animation_tests
            "${CMAKE_CURRENT_SOURCE_DIR}/animations/skeleton.xml"
            "${CMAKE_CURRENT_SOURCE_DIR}/animations/Stand_Idle_Short.anim"
            "${CMAKE_CURRENT_SOURCE_DIR}/animations/bs_move_simple.lua")
    endif()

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

    if(SCENE3D_BUILD_RAGDOLL AND SCENE3D_BUILD_ANIMATION)
        # Тесты GUI: хост сцены и панели редактора с headless ImGui (без окна
        # и OpenGL — виджеты рисуются в draw data). Исходники приложения
        # (Scene и панели) компилируются в цель, как и в исполняемые файлы
        # (scene3d_add_app); нужны обе подсистемы, потому что панели связаны
        # через хост.
        add_executable(gui_tests
            source/scene/Scene.cpp
            source/editorPanel.cpp
            source/editorDock.cpp
            source/animationPanel.cpp
            source/ragdollPanel.cpp
            tests/gui/testMain.cpp
            tests/gui/testSceneHost.cpp
            tests/gui/testAnimationPanel.cpp
            tests/gui/testEditorDock.cpp
        )

        target_compile_definitions(gui_tests PRIVATE
            SCENE3D_BUILD_RAGDOLL=1
            SCENE3D_BUILD_ANIMATION=1
            SCENE3D_GUI_TESTS=1)      # белый ящик: UI-состояние AnimationPanel

        target_include_directories(gui_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${CMAKE_CURRENT_SOURCE_DIR}/source")

        # Jolt подключается напрямую, как ragdoll_tests: ragdoll_core —
        # статическая библиотека, её зависимость от Jolt — PRIVATE. Glad —
        # заголовки glScene.h (их тянет ragdollDebugDraw.h); функции GL
        # тесты не вызывают.
        target_link_libraries(gui_tests PRIVATE
            scene3d_core animation_core ragdoll_plugin imgui glad GTest::gtest Jolt)

        if(MSVC)
            target_compile_options(gui_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
        endif()

        add_test(NAME gui_tests COMMAND gui_tests
            "${CMAKE_CURRENT_SOURCE_DIR}/animations/skeleton.xml"
            "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ragdoll/profiles/typeV_human.xml")
    endif()
endif()