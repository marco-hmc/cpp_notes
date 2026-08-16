cmake_minimum_required(VERSION 3.15.0)

project(sub)

file(GLOB LIB_SOURCES "src/*.cpp")
add_library(${PROJECT_NAME} STATIC ${LIB_SOURCES})

target_include_directories(${PROJECT_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# Use in-repo utils (catch, spdlog headers) as header-only. Do not require external spdlog library.
target_include_directories(${PROJECT_NAME} PUBLIC
    ${CMAKE_SOURCE_DIR}/utils
)

target_compile_definitions(${PROJECT_NAME} PRIVATE SPDLOG_HEADER_ONLY)

set(PARENT_PROJECT_NAME ${PROJECT_NAME})
add_subdirectory(test)
