cmake_minimum_required(VERSION 3.15.0)

project(${PARENT_PROJECT_NAME}_test)

include(CTest)
enable_testing()

# 自动收集所有 *_test.cpp 文件
file(GLOB TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp")

add_executable(${PARENT_PROJECT_NAME}_test ${TEST_SOURCES})

target_include_directories(${PARENT_PROJECT_NAME}_test
    PRIVATE
        ${CMAKE_SOURCE_DIR}/utils
        ${CMAKE_SOURCE_DIR}/${PARENT_PROJECT_NAME}/include
)

target_compile_definitions(${PARENT_PROJECT_NAME}_test
    PRIVATE SPDLOG_HEADER_ONLY
)

target_link_libraries(${PARENT_PROJECT_NAME}_test
    PRIVATE
        ${PARENT_PROJECT_NAME}
)

add_test(NAME ${PARENT_PROJECT_NAME}_test COMMAND ${PARENT_PROJECT_NAME}_test)
