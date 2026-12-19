cmake_minimum_required(VERSION 3.20)

project(osgMath LANGUAGES CXX)

add_library(osgMath STATIC
    src/Matrix_implementation.cpp 
    src/Matrix3.cpp 
    src/Matrixd.cpp 
    src/MatrixDecomposition.cpp 
    src/Matrixf.cpp 
    src/Matrixfa.cpp 
    src/Quat_implementation.cpp 
    src/Quatd.cpp 
    src/Quatf.cpp
)


target_include_directories(osgMath PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(osgMath PUBLIC cxx_std_23)
