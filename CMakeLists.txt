cmake_minimum_required(VERSION 3.21)
project(lbm-fluid-simulator VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(LBM_BUILD_APP "Build the program with the window" ON)

if (MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# The solver on its own: no window or graphics code.
add_library(lbm_core STATIC
    src/simulation/grid.cpp
    src/simulation/lbm_simulator.cpp
)
target_include_directories(lbm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

if (LBM_BUILD_APP)
    add_executable(lbm-fluid-simulator
        src/main.cpp
        src/core/application.cpp
        src/gpu/gpu_context.cpp
        src/gpu/buffer_manager.cpp
        src/gpu/compute_pipeline.cpp
        src/gpu/renderer.cpp
    )
    target_link_libraries(lbm-fluid-simulator PRIVATE lbm_core gdi32)
endif()
