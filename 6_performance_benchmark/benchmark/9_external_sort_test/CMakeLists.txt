project(external_sort_benchmark)

# 只编译 Google Benchmark 用例；共享实现头只 include 不编译
file(GLOB SOURCES "src/main.cpp" "src/case*.cpp")

include_directories("src")
include_directories(${CMAKE_SOURCE_DIR}/utils)

add_executable(${PROJECT_NAME} ${SOURCES})

find_package(benchmark REQUIRED)
target_link_libraries(${PROJECT_NAME} benchmark::benchmark benchmark::benchmark_main)
