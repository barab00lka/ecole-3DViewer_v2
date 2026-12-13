cmake_minimum_required(VERSION 3.14)
project(ec_matrix CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(ec_matrix STATIC 
	./helper.cc
	./operators.cc
	./arithmetic.cc
	./constructor.cc
)

target_include_directories(ec_matrix PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(ec_matrix PRIVATE
	-Wall -Wextra -Werror -pedantic -std=c++20
)

# option(BUILD_TESTS "Build ec_matrix tests" OFF)

# if(BUILD_TESTS)
#     enable_testing()
# 	find_package(GTest QUIET)
#     if (NOT GTest_FOUND)
#         include(FetchContent)
#         FetchContent_Declare(
#             googletest
#             GIT_REPOSITORY https://github.com/google/googletest.git
#             GIT_TAG        988ea2c1798de7779f656df2281dd36d6039a17a
#         )
#         set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
#         FetchContent_MakeAvailable(googletest)
#     endif()
#     file(GLOB TEST_SOURCES CONFIGURE_DEPENDS
#         "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cc"
#     )
#
#     add_executable(ec_matrix_tests ${TEST_SOURCES})
#     target_link_libraries(ec_matrix_tests PRIVATE
#         ec_matrix
#         GTest::gtest_main
#     )
#     target_compile_options(ec_matrix_tests PRIVATE
#         -Wall -Wextra -Werror
#     )
#
#     include(GoogleTest)
#     gtest_discover_tests(ec_matrix_tests)
# endif()
