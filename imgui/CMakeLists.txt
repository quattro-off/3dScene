# Dear ImGui (сторонний код, лежит в репозитории): панель приложения. Ядро и
# бэкенды SDL3 (imgui_impl_sdl3) и OpenGL3 (imgui_impl_opengl3). Собирается без
# /W4: предупреждения стороннего кода не смешиваются с предупреждениями
# собственного. SDL3 (SDL3::Headers) ищется корневым CMakeLists.txt.
add_library(imgui STATIC
    imgui.cpp
    imgui_draw.cpp
    imgui_tables.cpp
    imgui_widgets.cpp
    backends/imgui_impl_sdl3.cpp
    backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/backends"
)

target_link_libraries(imgui PUBLIC SDL3::Headers)

if(MSVC)
    # Исходники ImGui в UTF-8: без /utf-8 MSVC читает их в кодовой странице системы.
    target_compile_options(imgui PRIVATE /utf-8)
endif()
