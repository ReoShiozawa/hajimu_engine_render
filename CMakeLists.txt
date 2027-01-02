cmake_minimum_required(VERSION 3.20)
project(jp_engine_render C)

# Apple Clang 17 on newer macOS releases otherwise stamps plug-ins with the
# host OS version. Hajimu loads .hjp files dynamically, so keep the deployment
# target aligned with the oldest supported macOS release.
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# ── 出力ディレクトリ ────────────────────────────────────
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# ── はじむ インクルードパス ─────────────────────────────
if(NOT DEFINED HAJIMU_INCLUDE_DIR)
    foreach(P "../../jp/include" "../jp/include" "/usr/local/include/hajimu")
        if(EXISTS "${P}/hajimu_plugin.h")
            set(HAJIMU_INCLUDE_DIR "${P}")
            break()
        endif()
    endforeach()
    # 例えばLinux CIにローカルCJK fontがない場合は未検証として扱う。
    set_tests_properties(font_lifecycle PROPERTIES SKIP_RETURN_CODE 2)
endif()
if(NOT EXISTS "${HAJIMU_INCLUDE_DIR}/hajimu_plugin.h")
    message(FATAL_ERROR "hajimu_plugin.h が見つかりません。HAJIMU_INCLUDE_DIR を指定してください。")
endif()
message(STATUS "HAJIMU_INCLUDE_DIR = ${HAJIMU_INCLUDE_DIR}")

# ── SDL2 ────────────────────────────────────────────────
find_package(SDL2 REQUIRED)
message(STATUS "SDL2 found: ${SDL2_INCLUDE_DIRS}")

# ── ソースファイル ──────────────────────────────────────
set(ENG_RENDER_SOURCES
    src/eng_window.c
    src/eng_shader.c
    src/eng_texture.c
    src/eng_batch.c
    src/eng_camera.c
    src/eng_path.c
    src/eng_font.c
    src/plugin.c
)

# ── ターゲット ──────────────────────────────────────────
add_library(engine_render SHARED ${ENG_RENDER_SOURCES})
if(WIN32)
    target_sources(engine_render PRIVATE src/win_gl.c)
endif()

# 出力名: engine_render.hjp
set_target_properties(engine_render PROPERTIES
    PREFIX     ""
    SUFFIX     ".hjp"
    OUTPUT_NAME "engine_render"
)

target_include_directories(engine_render PRIVATE
    ${HAJIMU_INCLUDE_DIR}
    ${SDL2_INCLUDE_DIRS}
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/vendor
    ${CMAKE_SOURCE_DIR}/src
)

# ── macOS OpenGL ────────────────────────────────────────
if(APPLE)
    target_compile_definitions(engine_render PRIVATE GL_SILENCE_DEPRECATION)
    target_link_libraries(engine_render PRIVATE
        ${SDL2_LIBRARIES}
        "-framework OpenGL"
        "-framework CoreFoundation"
    )
elseif(UNIX)
    target_link_libraries(engine_render PRIVATE
        ${SDL2_LIBRARIES}
        GL
        m
        ${CMAKE_DL_LIBS}
    )
elseif(WIN32)
    target_link_libraries(engine_render PRIVATE
        ${SDL2_LIBRARIES}
        opengl32
    )
endif()

# ── コンパイルオプション ────────────────────────────────
target_compile_options(engine_render PRIVATE
    -O2 -Wall -Wextra -Wno-unused-parameter
)

option(ENGINE_GL_TESTS "Build SDL/OpenGL regression tests (display required)" OFF)
if(ENGINE_GL_TESTS AND UNIX)
    enable_testing()
    foreach(test_name texture_queue canvas sketch_target context dirty_region font_lifecycle)
        add_executable(${test_name} tests/test_${test_name}.c)
        target_include_directories(${test_name} PRIVATE include src ${SDL2_INCLUDE_DIRS})
        target_link_libraries(${test_name} PRIVATE engine_render ${SDL2_LIBRARIES})
        if(APPLE)
            target_link_libraries(${test_name} PRIVATE "-framework OpenGL")
        else()
            target_link_libraries(${test_name} PRIVATE GL m)
        endif()
        add_test(NAME ${test_name} COMMAND ${test_name})
    endforeach()
    # 例えばLinux CIにローカルCJK fontがない場合は未検証として扱う。
    set_tests_properties(font_lifecycle PROPERTIES SKIP_RETURN_CODE 2)
endif()
