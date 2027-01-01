# --- Ядро: скелет, его прямая кинематика и математика (без GUI) ------------------
add_library(scene3d_core STATIC
    skeleton.cpp
    tinyxml2.cpp
)

target_compile_features(scene3d_core PUBLIC cxx_std_23)

# Математика — osgMath (Vec3d, Quatd, Matrixd): заголовки <osg/...>.
target_link_libraries(scene3d_core PUBLIC osgMath)

target_include_directories(scene3d_core PUBLIC
    "${PROJECT_SOURCE_DIR}"                    # контейнеры ed/ (ed/string.h, ed/vector.h, ...)
    "${CMAKE_CURRENT_SOURCE_DIR}"              # bone.h, skeleton.h, chainPosition.h, tinyxml2.h
)

if(MSVC)
    # Флаги, соответствующие прежнему tasks.json (/EHsc добавляется CMake автоматически)
    target_compile_options(scene3d_core PRIVATE /W4 /permissive- /utf-8 ${OSGMATH_WARNING_FLAGS})
endif()
