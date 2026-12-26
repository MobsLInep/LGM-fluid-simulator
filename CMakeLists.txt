cmake_minimum_required(VERSION 3.25)
project(lbm-fluid-simulator VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
get_property(LBM_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if (NOT LBM_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(LBM_BUILD_APP "Build the program with the window" ON)
option(LBM_TEST_WINDOW "Also run the test that opens a real window" OFF)

include(FetchContent)

add_library(lbm_warnings INTERFACE)
if (MSVC)
    target_compile_options(lbm_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(lbm_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

# The solver on its own: no window or graphics code.
add_library(lbm_core STATIC
    src/simulation/lbm_simulator.cpp
    src/simulation/lbm_simulator_3d.cpp
)
target_include_directories(lbm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lbm_core PRIVATE lbm_warnings)

# Threads are optional: Apple's compiler comes without OpenMP. Vectorising the
# inner loop needs only a compiler flag.
find_package(OpenMP COMPONENTS CXX)
if (MSVC)
    target_compile_options(lbm_core PRIVATE /openmp:experimental)
    target_compile_definitions(lbm_core PRIVATE LBM_SIMD _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(lbm_core PRIVATE -fopenmp-simd)
    target_compile_definitions(lbm_core PRIVATE LBM_SIMD)
    if (OpenMP_CXX_FOUND)
        target_link_libraries(lbm_core PUBLIC OpenMP::OpenMP_CXX)
    endif()
endif()

# Presets, colours and measurements: everything the program does that needs
# neither a window nor raylib.
add_library(lbm_scene STATIC
    src/core/render.cpp
    src/core/render_3d.cpp
    src/core/scene.cpp
    src/core/scene_3d.cpp
    src/core/strouhal.cpp
)
target_link_libraries(lbm_scene PUBLIC lbm_core PRIVATE lbm_warnings)
if (MSVC)
    # Elsewhere the flag for threads comes with lbm_core.
    target_compile_options(lbm_scene PRIVATE /openmp:experimental)
endif()

if (LBM_BUILD_APP)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
        URL https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
        URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
        SYSTEM)
    FetchContent_MakeAvailable(raylib)

    add_library(lbm_app STATIC src/core/headless.cpp src/core/window.cpp src/core/window_3d.cpp src/core/window_check.cpp)
    target_link_libraries(lbm_app PUBLIC lbm_scene PRIVATE lbm_warnings raylib)

    add_executable(lbm-fluid-simulator src/main.cpp)
    target_link_libraries(lbm-fluid-simulator PRIVATE lbm_app lbm_warnings)
endif()

add_executable(lbm_bench bench/bench.cpp)
target_link_libraries(lbm_bench PRIVATE lbm_core lbm_warnings)

include(CTest)
if (BUILD_TESTING)
    FetchContent_Declare(doctest
        URL https://github.com/doctest/doctest/archive/refs/tags/v2.5.3.tar.gz
        URL_HASH SHA256=174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331)
    FetchContent_MakeAvailable(doctest)
    include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)

    add_executable(lbm_tests tests/main.cpp tests/test_units.cpp tests/test_flows.cpp tests/test_stepping.cpp tests/test_3d.cpp)
    target_link_libraries(lbm_tests PRIVATE lbm_core lbm_warnings doctest::doctest)
    # Tests that run at the same time compete for the processor. Threads that
    # wait should then leave it to the others.
    doctest_discover_tests(lbm_tests PROPERTIES ENVIRONMENT "OMP_WAIT_POLICY=passive")

    if (LBM_BUILD_APP)
        add_executable(app_tests tests/main.cpp tests/test_scene.cpp tests/test_scene_3d.cpp tests/test_headless.cpp)
        target_link_libraries(app_tests PRIVATE lbm_app lbm_warnings raylib doctest::doctest)
        doctest_discover_tests(app_tests PROPERTIES ENVIRONMENT "OMP_WAIT_POLICY=passive")
        if (LBM_TEST_WINDOW)
            add_test(NAME "the window shows moving fluid within a second" COMMAND lbm-fluid-simulator --check-window)
            add_test(NAME "the window shows moving fluid in 3D" COMMAND lbm-fluid-simulator --3d --check-window)
            set_tests_properties("the window shows moving fluid within a second" "the window shows moving fluid in 3D" PROPERTIES RUN_SERIAL ON TIMEOUT 60)
        endif()
    endif()
endif()
