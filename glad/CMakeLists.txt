# glad (сторонний код, сгенерирован glad 2.0.8): заголовки OpenGL 3.3 Core и
# загрузчик его функций для собственной отрисовки скелета. Собирается без /W4:
# предупреждения стороннего кода не смешиваются с предупреждениями собственного.
add_library(glad STATIC
    src/gl.c
)

target_include_directories(glad PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
