cmake_minimum_required(VERSION 3.20)
project(jp_engine_3d C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# ─── hajimu_plugin.h ───────────────────────────────────
find_path(HAJIMU_INCLUDE_DIR hajimu_plugin.h
    PATHS
        ${CMAKE_SOURCE_DIR}/../../jp/include
        ${CMAKE_SOURCE_DIR}/../jp/include
        /usr/local/include/hajimu
    REQUIRED)
message(STATUS "hajimu include: ${HAJIMU_INCLUDE_DIR}")

# ─── SDL2 ──────────────────────────────────────────────
find_package(SDL2 REQUIRED)

# ─── ターゲット ────────────────────────────────────────
set(SRCS
    src/eng_3d.c
    src/plugin.c
)

add_library(engine_3d SHARED ${SRCS})
if(WIN32)
    target_sources(engine_3d PRIVATE src/win_gl.c)
endif()

set_target_properties(engine_3d PROPERTIES
    PREFIX  ""
    SUFFIX  ".hjp"
    OUTPUT_NAME "engine_3d"
)

target_include_directories(engine_3d PRIVATE
    ${HAJIMU_INCLUDE_DIR}
    ${SDL2_INCLUDE_DIRS}
    include
    vendor
    src
)

# ─── macOS: OpenGL フレームワーク ─────────────────────
if (APPLE)
    target_compile_definitions(engine_3d PRIVATE GL_SILENCE_DEPRECATION)
    target_link_libraries(engine_3d PRIVATE
        ${SDL2_LIBRARIES}
        "-framework OpenGL"
        "-framework CoreFoundation"
    )
else()
    find_package(OpenGL REQUIRED)
    target_link_libraries(engine_3d PRIVATE
        ${SDL2_LIBRARIES}
        OpenGL::GL
        m
        ${CMAKE_DL_LIBS}
    )
endif()

target_compile_options(engine_3d PRIVATE
    -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
)

option(ENGINE_GL_TESTS "Build SDL/OpenGL regression tests (display required)" OFF)
if(ENGINE_GL_TESTS AND UNIX)
    enable_testing()
    foreach(test_name scene_hierarchy indexed_mesh viewport context semantic_pick section_cap multiview)
        add_executable(${test_name} tests/test_${test_name}.c)
        if(test_name STREQUAL "context")
            target_compile_definitions(${test_name} PRIVATE ENGINE_CONTEXT_3D)
        endif()
        target_include_directories(${test_name} PRIVATE include src ${SDL2_INCLUDE_DIRS})
        target_link_libraries(${test_name} PRIVATE engine_3d ${SDL2_LIBRARIES})
        if(APPLE)
            target_link_libraries(${test_name} PRIVATE "-framework OpenGL")
        else()
            target_link_libraries(${test_name} PRIVATE GL m)
        endif()
        if(test_name STREQUAL "viewport")
            add_test(NAME ${test_name} COMMAND ${test_name}
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/uv-grid.ppm"
                     "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/normal-y.ppm")
        else()
            add_test(NAME ${test_name} COMMAND ${test_name})
        endif()
    endforeach()
    add_executable(bench_viewport tests/bench_viewport.c)
    target_include_directories(bench_viewport PRIVATE include ${SDL2_INCLUDE_DIRS})
    target_link_libraries(bench_viewport PRIVATE engine_3d ${SDL2_LIBRARIES})
    if(APPLE)
        target_link_libraries(bench_viewport PRIVATE "-framework OpenGL")
    else()
        target_link_libraries(bench_viewport PRIVATE GL m)
    endif()
endif()
