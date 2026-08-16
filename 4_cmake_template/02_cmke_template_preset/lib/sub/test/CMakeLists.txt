include(CTest)
enable_testing()

add_executable(${PARENT_PROJECT_NAME}_test ${PARENT_PROJECT_NAME}_test.cpp)

find_package(GTest REQUIRED)
find_package(Threads REQUIRED)

include(GoogleTest)

target_link_libraries(${PARENT_PROJECT_NAME}_test
    PRIVATE
        ${PARENT_PROJECT_NAME}
        GTest::gtest
        GTest::gtest_main
        Threads::Threads
)

gtest_discover_tests(${PARENT_PROJECT_NAME}_test)

target_include_directories(${PARENT_PROJECT_NAME}_test PUBLIC
    ${CMAKE_SOURCE_DIR}/${PARENT_PROJECT_NAME}/include
)