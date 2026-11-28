cmake_minimum_required(VERSION 3.20)

cmake_policy(SET CMP0091 NEW)

project(GTASABodyMorph LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/safetyhook")

add_library(GTASABodyMorph SHARED
    src/main.cpp
    src/config.cpp
    src/log.cpp
    "${SH_DIR}/safetyhook.cpp"
    "${SH_DIR}/Zydis.c"
)

target_include_directories(GTASABodyMorph PRIVATE
    src
    "${SH_DIR}"
)

target_compile_definitions(GTASABodyMorph PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

target_link_libraries(GTASABodyMorph PRIVATE user32)

if (MSVC)
    target_compile_options(GTASABodyMorph PRIVATE /utf-8 /EHsc /W3)
    set_property(TARGET GTASABodyMorph PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()

set_target_properties(GTASABodyMorph PROPERTIES
    OUTPUT_NAME "GTASABodyMorph"
    PREFIX ""
    SUFFIX ".asi"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/dist"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/dist"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/dist"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/dist"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/dist"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/dist"
)
