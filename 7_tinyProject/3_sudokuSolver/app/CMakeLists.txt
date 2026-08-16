project(Executable)

file(GLOB_RECURSE SOURCES "src/*.cpp")
file(GLOB_RECURSE HEADERS "include/*.h")

add_executable(${PROJECT_NAME} ${SOURCES})

ADD_LIB_MODULE(${PROJECT_NAME} sudoku)
