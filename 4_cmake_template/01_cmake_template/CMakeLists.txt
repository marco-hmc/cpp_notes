cmake_minimum_required(VERSION 3.15.0)

project(MyProjce)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)

include(CTest)
enable_testing()

include(${CMAKE_SOURCE_DIR}/cmake/linkDll.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/TargetGroups.cmake)

add_library(spdlog_local INTERFACE)
target_include_directories(spdlog_local INTERFACE ${CMAKE_SOURCE_DIR}/utils)
target_compile_definitions(spdlog_local INTERFACE SPDLOG_HEADER_ONLY FMT_HEADER_ONLY)

add_library(spdlog::spdlog ALIAS spdlog_local)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/libs)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/libs)

add_subdirectory(app)

# ----- build lib && dll ----- #
add_subdirectories("lib")
add_subdirectories("dll")

set_property(GLOBAL PROPERTY USE_FOLDERS ON)
target_group_all()