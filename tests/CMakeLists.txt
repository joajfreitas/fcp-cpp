cmake_minimum_required(VERSION 3.16)
project(fcp_tests CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Embed)
find_package(pybind11 CONFIG REQUIRED)
find_package(GTest REQUIRED)

# The sources under test live in ../src (main.cpp is intentionally excluded)
set(FCP_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../src)
file(GLOB FCP_SOURCES ${FCP_SRC_DIR}/*.cpp)
list(FILTER FCP_SOURCES EXCLUDE REGEX ".*/main\\.cpp$")

add_library(fcp_lib STATIC ${FCP_SOURCES})
target_include_directories(fcp_lib PUBLIC ${FCP_SRC_DIR})
target_link_libraries(fcp_lib PUBLIC pybind11::embed)

add_executable(test_fcp test_fcp.cpp)
# absolute path to the .fcp used by the tests (it sits next to this file)
target_compile_definitions(test_fcp PRIVATE
        FCP_TEST_FILE="${CMAKE_CURRENT_SOURCE_DIR}/test_fcp.fcp")
target_link_libraries(test_fcp PRIVATE fcp_lib GTest::gtest)

enable_testing()
add_test(NAME test_fcp COMMAND test_fcp)
