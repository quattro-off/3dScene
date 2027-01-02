# --- Тесты ---------------------------------------------------------------------
# Тесты вне каталогов библиотек (тесты плагинов — в CMakeLists.txt их каталогов).
# Google Test подключён корневым CMakeLists.txt.

# Тесты математики osgMath (дополнения <osg/mathCompat.h>), загрузчика скелета,
# геометрии рендерера, ввода игрока и препятствий для его камеры: без окна,
# контекста OpenGL и SDL - состояние устройств задаётся напрямую, проверяется
# только то, что не вызывает функции GL.
add_executable(scene3d_tests
    testMain.cpp
    testMath.cpp
    testLoader.cpp
    testLoaderJson.cpp
)

target_link_libraries(scene3d_tests PRIVATE scene3d_core glad GTest::gtest)

target_include_directories(scene3d_tests PRIVATE
    "${PROJECT_SOURCE_DIR}/source"       # glScene.h
)

target_compile_features(scene3d_tests PRIVATE cxx_std_23)

if(SCENE3D_BUILD_CHARACTER)
    # Геометрия рендерера (testGlScene.cpp), ввод игрока
    # (source/playerInput.h, testPlayerInput.cpp) и препятствия для
    # камеры (source/playerCamera.h, testPlayerCamera.cpp): SDL3 нужны
    # только заголовки (клавиши и кнопки мыши).
    target_sources(scene3d_tests PRIVATE testGlScene.cpp testPlayerInput.cpp
                   testPlayerCamera.cpp)
    target_link_libraries(scene3d_tests PRIVATE character_core imgui SDL3::Headers)
endif()

if(MSVC)
    target_compile_options(scene3d_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()

add_test(NAME scene3d_tests COMMAND scene3d_tests "${PROJECT_SOURCE_DIR}/animations/skeleton.xml"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")

if(SCENE3D_BUILD_RAGDOLL AND SCENE3D_BUILD_ANIMATION)
    # Тесты GUI: хост сцены и панели редактора с headless ImGui (без окна
    # и OpenGL — виджеты рисуются в draw data). Исходники приложения
    # (Scene и панели) компилируются в цель, как и в исполняемые файлы
    # (scene3d_add_app в source/CMakeLists.txt); нужны обе подсистемы, потому
    # что панели связаны через хост.
    add_executable(gui_tests
        ${PROJECT_SOURCE_DIR}/source/scene/Scene.cpp
        ${PROJECT_SOURCE_DIR}/source/editorPanel.cpp
        ${PROJECT_SOURCE_DIR}/source/editorDock.cpp
        ${PROJECT_SOURCE_DIR}/source/animationPanel.cpp
        ${PROJECT_SOURCE_DIR}/source/ragdollPanel.cpp
        gui/testMain.cpp
        gui/testSceneHost.cpp
        gui/testAnimationPanel.cpp
        gui/testEditorDock.cpp
    )

    target_compile_definitions(gui_tests PRIVATE
        SCENE3D_BUILD_RAGDOLL=1
        SCENE3D_BUILD_ANIMATION=1
        SCENE3D_GUI_TESTS=1)      # белый ящик: UI-состояние AnimationPanel

    target_include_directories(gui_tests PRIVATE
        "${PROJECT_SOURCE_DIR}"
        "${PROJECT_SOURCE_DIR}/source")

    # Jolt подключается напрямую, как ragdoll_tests: ragdoll_core —
    # статическая библиотека, её зависимость от Jolt — PRIVATE. Glad —
    # заголовки glScene.h (их тянет ragdollDebugDraw.h); функции GL
    # тесты не вызывают.
    target_link_libraries(gui_tests PRIVATE
        scene3d_core animation_core ragdoll_plugin imgui glad GTest::gtest Jolt)

    if(SCENE3D_BUILD_WOS)
        # Редактор WOS (source/worldEditor.h, worldPanel.h, worldViewport.h):
        # логика редактора, вкладка World с headless ImGui и математика viewport
        # (gui/testWorldPanel.cpp). Тот же белый ящик SCENE3D_GUI_TESTS: строки
        # иерархии и видимость модальных окон панели. Дополнительных библиотек
        # кроме wos_core не нужно; символы SCENE3D_BUILD_WOS панель не использует.
        target_sources(gui_tests PRIVATE
            ${PROJECT_SOURCE_DIR}/source/worldEditor.cpp
            ${PROJECT_SOURCE_DIR}/source/worldPanel.cpp
            ${PROJECT_SOURCE_DIR}/source/worldViewport.cpp
            gui/testWorldPanel.cpp)
        target_link_libraries(gui_tests PRIVATE wos_core)
    endif()

    if(MSVC)
        target_compile_options(gui_tests PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    # Аргументы - skeleton.xml и профиль Ragdoll (пути берёт test::main);
    # сцену для тестов WOS gui/testWorldPanel.cpp находит относительно
    # skeleton.xml (каталог данных приложения / scenes/sample.xml).
    add_test(NAME gui_tests COMMAND gui_tests
        "${PROJECT_SOURCE_DIR}/animations/skeleton.xml"
        "${PROJECT_SOURCE_DIR}/plugins/ragdoll/profiles/typeV_human.xml"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
