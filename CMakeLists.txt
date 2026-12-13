# PRISMGUI — universal cross-language GUI framework.
# Top-level build: engine + C ABI + tests + examples.
cmake_minimum_required(VERSION 3.16)
project(prismgui
    VERSION 0.1.0
    DESCRIPTION "PRISMGUI universal cross-language GUI framework"
    LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/utf-8)
endif()
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()
set(CMAKE_BUILD_RPATH "${CMAKE_BINARY_DIR}")

option(PRISM_BUILD_SHARED "Build the shared library with the stable C ABI" ON)
option(PRISM_BUILD_TESTS "Build unit and integration tests" ON)
option(PRISM_BUILD_EXAMPLES "Build example applications" ON)
option(PRISM_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# ---------------------------------------------------------------- warnings --
if(MSVC)
    add_compile_options(/W4)
    if(PRISM_WARNINGS_AS_ERRORS)
        add_compile_options(/WX)
    endif()
else()
    add_compile_options(-Wall -Wextra)
    if(PRISM_WARNINGS_AS_ERRORS)
        add_compile_options(-Werror)
    endif()
endif()

# --------------------------------------------------- generated font source --
set(PRISM_FONT_TTF "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts/PublicSans-Regular.ttf")
set(PRISM_FONT_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/font_data_default.cpp")
add_custom_command(
    OUTPUT "${PRISM_FONT_CPP}"
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${PRISM_FONT_TTF}
        -DOUTPUT=${PRISM_FONT_CPP}
        -DSYMBOL=prism_default_font_ttf
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake"
    DEPENDS "${PRISM_FONT_TTF}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake"
    COMMENT "Embedding default font (Public Sans)")

# ------------------------------------------------------------------ engine --
set(PRISM_ENGINE_SOURCES
    engine/core/log.cpp
    engine/rendering/draw_list.cpp
    engine/rendering/font.cpp
    engine/rendering/gpu_factory.cpp
    engine/rendering/gpu_gl.cpp
    engine/rendering/gpu_vk.cpp
    engine/rendering/gpu_dx11.cpp
    engine/rendering/png.cpp
    engine/styling/theme.cpp
    engine/events/input.cpp
    engine/widgets/painter.cpp
    engine/widgets/immediate.cpp
    engine/widgets/retained.cpp
    engine/platform/platform.cpp
    engine/platform/window_headless.cpp
    engine/api/c_api.cpp
    backends/software/rasterizer.cpp
    "${PRISM_FONT_CPP}")

if(WIN32)
    list(APPEND PRISM_ENGINE_SOURCES engine/platform/window_win32.cpp)
    # Win32 windowing + DIB presentation.
    # user32/gdi32: windowing + DIB presentation; opengl32: legacy WGL
    # entry points (wglCreateContext/MakeCurrent/GetProcAddress) for the
    # OpenGL backend — all ship with the Windows SDK.
    set(PRISM_PLATFORM_LIBS user32 gdi32 opengl32 d3d11 dxgi d3dcompiler)
elseif(UNIX)
    list(APPEND PRISM_ENGINE_SOURCES engine/platform/window_x11.cpp)
    set(PRISM_PLATFORM_LIBS "")
else()
    set(PRISM_PLATFORM_LIBS "")
endif()

add_library(prismgui_obj OBJECT ${PRISM_ENGINE_SOURCES})
target_include_directories(prismgui_obj
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vulkan/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/x11/include")
target_link_libraries(prismgui_obj PUBLIC ${CMAKE_DL_LIBS})
target_compile_definitions(prismgui_obj PRIVATE PRISM_BUILD_SHARED)

if(PRISM_BUILD_SHARED)
    add_library(prismgui SHARED $<TARGET_OBJECTS:prismgui_obj>)
    target_include_directories(prismgui PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>)
    target_link_libraries(prismgui PUBLIC ${CMAKE_DL_LIBS} ${PRISM_PLATFORM_LIBS})
    set_target_properties(prismgui PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        OUTPUT_NAME prismgui)
    add_library(prismgui::prismgui ALIAS prismgui)
else()
    add_library(prismgui STATIC $<TARGET_OBJECTS:prismgui_obj>)
    target_include_directories(prismgui PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>)
    target_link_libraries(prismgui PUBLIC ${CMAKE_DL_LIBS} ${PRISM_PLATFORM_LIBS})
    add_library(prismgui::prismgui ALIAS prismgui)
endif()

# ------------------------------------------------------------------- tests --
if(PRISM_BUILD_TESTS)
    enable_testing()
    add_executable(prism_tests
        tests/test_main.cpp
        tests/test_core.cpp
        tests/test_theme.cpp
        tests/test_draw_list.cpp
        tests/test_font.cpp
        tests/test_png.cpp
        tests/test_rasterizer.cpp
        tests/test_immediate.cpp
        tests/test_retained.cpp
        tests/test_platform.cpp
        tests/test_cpp_api.cpp
        $<TARGET_OBJECTS:prismgui_obj>)
    target_include_directories(prism_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(prism_tests PRIVATE ${CMAKE_DL_LIBS} ${PRISM_PLATFORM_LIBS})
    add_test(NAME unit_tests COMMAND prism_tests)

    add_executable(prism_c_abi_test tests/test_c_abi.c
        $<TARGET_OBJECTS:prismgui_obj>)
    target_include_directories(prism_c_abi_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(prism_c_abi_test PRIVATE ${CMAKE_DL_LIBS} ${PRISM_PLATFORM_LIBS})
    if(NOT MSVC)
        target_link_libraries(prism_c_abi_test PRIVATE m)
    endif()
    add_test(NAME c_abi_test COMMAND prism_c_abi_test)

    if(PRISM_BUILD_SHARED)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_FOUND)
            add_test(NAME python_binding_test
                COMMAND ${Python3_EXECUTABLE}
                    "${CMAKE_CURRENT_SOURCE_DIR}/bindings/python/test_binding.py")
            set_tests_properties(python_binding_test PROPERTIES
                ENVIRONMENT "PRISMGUI_LIBRARY=$<TARGET_FILE:prismgui>;PRISMGUI_ROOT=${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
    endif()
endif()

# ---------------------------------------------------------------- examples --
if(PRISM_BUILD_EXAMPLES)
    foreach(example immediate_demo retained_demo)
        add_executable(${example} examples/${example}/main.cpp)
        target_link_libraries(${example} PRIVATE prismgui)
        if(WIN32 AND PRISM_BUILD_SHARED)
            target_compile_definitions(${example} PRIVATE PRISM_USE_SHARED)
        endif()
    endforeach()
    add_executable(c_demo examples/c_demo/main.c)
    target_link_libraries(c_demo PRIVATE prismgui)
    if(WIN32 AND PRISM_BUILD_SHARED)
        target_compile_definitions(c_demo PRIVATE PRISM_USE_SHARED)
    endif()
endif()

# ----------------------------------------------------------------- install --
include(GNUInstallDirs)
install(TARGETS prismgui
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/prismgui DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
