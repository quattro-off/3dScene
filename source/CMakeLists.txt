# --- Приложение ----------------------------------------------------------------
# Оба исполняемых файла стоят на одной сцене - хост scene/Scene.cpp: скелеты,
# плагин Ragdoll, стадия update(deltaTime) - и собираются одной функцией:
#   scene3d        - сцена скелета: док-панель редактора (вкладки Animation и
#                    Ragdoll) и орбитальная камера;
#   scene3d_editor - та же сцена в игровом режиме: цикл игрока (персонаж плагина
#                    character и его камера, scene3d_editor.cpp). Цель
#                    добавляется при SCENE3D_BUILD_CHARACTER.
# Исходник main - <target>.cpp.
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
            "${PROJECT_SOURCE_DIR}/SDL3/lib/x64/SDL3.dll"
            "$<TARGET_FILE_DIR:scene3d>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/imgui/misc/fonts/Roboto-Medium.ttf"
            "$<TARGET_FILE_DIR:scene3d>"
    COMMENT "Copying SDL3.dll and the panel font"
)
