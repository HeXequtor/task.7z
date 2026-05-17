cmake_minimum_required(VERSION 3.14)
project(port_checker LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(port_checker
    src/main.cpp
    src/parser.cpp
    src/checker.cpp
)
target_include_directories(port_checker PRIVATE src)

option(BUILD_TESTS "Build tests" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
