cmake_minimum_required(VERSION 3.24)
project(LarpStoryProbe LANGUAGES C CXX)

set(shvi_revision "scripthook-vi-78032d49a1e67941f370962707bb324670f82ca1")
set(shvi_default "${CMAKE_CURRENT_SOURCE_DIR}/../external/${shvi_revision}")
set(SHVI_SOURCE_DIR "${shvi_default}" CACHE PATH "ScriptHook VI source directory")
if(NOT EXISTS "${SHVI_SOURCE_DIR}/sdk/include/shvi/shvi.h" OR
   NOT EXISTS "${SHVI_SOURCE_DIR}/samples/trainer/trainer.hpp")
    message(FATAL_ERROR "Set SHVI_SOURCE_DIR to the ScriptHook VI checkout containing the SDK and trainer sample.")
endif()

add_library(story_probe MODULE story_probe.cpp coop_input_bridge.cpp)
target_compile_features(story_probe PRIVATE cxx_std_17)
target_include_directories(story_probe PRIVATE
    "${SHVI_SOURCE_DIR}/sdk/include"
    "${SHVI_SOURCE_DIR}/samples/trainer")
target_link_libraries(story_probe PRIVATE user32)
set_target_properties(story_probe PROPERTIES SUFFIX ".asi")

option(LARP_BUILD_SHVI_CAMERA_CORE "Build ScriptHook VI with scoped co-op camera creation" OFF)
if(LARP_BUILD_SHVI_CAMERA_CORE)
    include(coop_camera_core.cmake)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(coop_regression
        build/coop_regression.cpp
        build/bridge_regression.cpp
        coop_input_bridge.cpp)
    target_compile_features(coop_regression PRIVATE cxx_std_17)
    target_include_directories(coop_regression PRIVATE
        "${SHVI_SOURCE_DIR}/sdk/include"
        "${SHVI_SOURCE_DIR}/samples/trainer")
    target_link_libraries(coop_regression PRIVATE user32)
    add_test(NAME coop_regression COMMAND coop_regression)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)  # every language file complete, placeholders intact, en.ini up to date
        add_test(NAME translations COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/../tools/i18n-check.py" --strict)
    endif()
endif()

# TwinPort second view (experimental): the viewer of the runner's shared frame.
add_executable(twinport_second_view WIN32 ../viewer/second_view.cpp)
target_compile_features(twinport_second_view PRIVATE cxx_std_17)
target_link_libraries(twinport_second_view PRIVATE user32 gdi32 winmm shell32)
if(BUILD_TESTING)
    add_executable(frame_convert_test ../viewer/frame_convert_test.cpp)
    target_compile_features(frame_convert_test PRIVATE cxx_std_17)
    add_test(NAME frame_convert COMMAND frame_convert_test)
endif()
