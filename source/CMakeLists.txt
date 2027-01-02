# --- Приложение ----------------------------------------------------------------
#   scene3d        - сцена скелета: хост scene/Scene.cpp (скелеты, плагин Ragdoll,
#                    стадия update(deltaTime)), док-панель редактора (вкладки
#                    Animation и Ragdoll) и орбитальная камера. Собирается
#                    функцией scene3d_add_app (исходник main - <target>.cpp);
#   scene3d_editor - редактор WOS (World Object System): своя цель ниже, без
#                    хоста сцены и вкладок Animation/Ragdoll (они остаются в
#                    scene3d). Добавляется при SCENE3D_BUILD_CHARACTER и
#                    SCENE3D_BUILD_WOS.
function(scene3d_add_app target)
    add_executable(${target}
        ${target}.cpp
        scene/Scene.cpp
    )

    target_link_libraries(${target} PRIVATE
        scene3d_core
        imgui
        glad
        SDL3::SDL3
    )

    target_include_directories(${target} PRIVATE
                     "${PROJECT_SOURCE_DIR}"
    )

    if(SCENE3D_BUILD_RAGDOLL OR SCENE3D_BUILD_ANIMATION)
        # Док-панель редактора (editorPanel.cpp, editorDock.cpp): общие
        # окно, вкладки Animation/Ragdoll и отрисовка скелета с отладкой Ragdoll;
        # только при собранной хотя бы одной подсистеме.
        target_sources(${target} PRIVATE editorPanel.cpp editorDock.cpp)
    endif()

    if(SCENE3D_BUILD_RAGDOLL)
        # Макрос включает в scene/Scene.h реализацию ragdoll::IRagdollScene; без него
        # хост остаётся только владельцем скелетов.
        target_link_libraries(${target} PRIVATE ragdoll_plugin)
        target_compile_definitions(${target} PRIVATE SCENE3D_BUILD_RAGDOLL=1)
        # Панель вкладки Ragdoll и отладочная отрисовка (ragdollPanel.cpp,
        # ragdollDebugDraw.h): только при собранном плагине.
        target_sources(${target} PRIVATE ragdollPanel.cpp)
    endif()

    if(SCENE3D_BUILD_ANIMATION)
        # Макрос включает в scene/Scene.h владение AnimationSource; вкладка
        # Animation (animationPanel.cpp) — только при собранной подсистеме.
        target_link_libraries(${target} PRIVATE animation_core)
        target_compile_definitions(${target} PRIVATE SCENE3D_BUILD_ANIMATION=1)
        target_sources(${target} PRIVATE animationPanel.cpp)
    endif()

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()
endfunction()

scene3d_add_app(scene3d)

if(SCENE3D_BUILD_CHARACTER AND SCENE3D_BUILD_WOS)
    # Редактор WOS (docs/Character/World_Object_System_GUI_v0.1.md): мир объектов
    # wos::World под app::WorldEditor (worldEditor.cpp), GUI WOS (worldPanel.cpp:
    # меню, тулбар режимов, вкладка World, модальные окна), viewport (worldViewport.cpp:
    # выбор мышью, gizmo, прокси объектов) и цикл игрока плагина character —
    # свободная камера вне Simulation и камера игрока в нём (scene3d_editor.cpp).
    # Хост scene::Scene, панели Animation/Ragdoll и Jolt сюда не входят.
    add_executable(scene3d_editor
        scene3d_editor.cpp
        worldEditor.cpp
        worldPanel.cpp
        worldViewport.cpp
    )

    target_link_libraries(scene3d_editor PRIVATE
        scene3d_core
        imgui
        glad
        SDL3::SDL3
        character_core
        wos_core
    )

    target_include_directories(scene3d_editor PRIVATE
                     "${PROJECT_SOURCE_DIR}"
    )

    if(MSVC)
        target_compile_options(scene3d_editor PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
    endif()

    # SDL3.dll и шрифт копируются после сборки scene3d; зависимость ставит
    # scene3d_editor после него - копии идут последовательно (без гонки при
    # параллельной сборке), а сборка одного scene3d_editor приносит и SDL3.dll.
    add_dependencies(scene3d_editor scene3d)
endif()

# SDL3.dll и шрифт панели (Roboto Medium, latin + кириллица) нужны рядом с exe;
# оба исполняемых файла лежат в одном каталоге build/.
add_custom_command(TARGET scene3d POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/SDL3/lib/x64/SDL3.dll"
            "$<TARGET_FILE_DIR:scene3d>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/imgui/misc/fonts/Roboto-Medium.ttf"
            "$<TARGET_FILE_DIR:scene3d>"
    COMMENT "Copying SDL3.dll and the panel font"
)
