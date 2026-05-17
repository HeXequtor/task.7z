include(FetchContent)
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
FetchContent_MakeAvailable(googletest)

add_executable(test_parser
    test_parser.cpp
    ../src/parser.cpp
)
target_include_directories(test_parser PRIVATE ../src)
target_link_libraries(test_parser PRIVATE GTest::gtest_main)

add_executable(test_checker
    test_checker.cpp
    ../src/parser.cpp
    ../src/checker.cpp
)
target_include_directories(test_checker PRIVATE ../src)
target_link_libraries(test_checker PRIVATE GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(test_parser)
gtest_discover_tests(test_checker)
