cmake_minimum_required(VERSION 3.10)
project(Cinderpipe CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -O2)

add_executable(cinderpipe
  src/main.cpp
  src/pipeline.cpp
  src/sandbox.cpp
  src/report.cpp
)
target_include_directories(cinderpipe PRIVATE include)

enable_testing()
add_executable(cinderpipe_tests tests/test_pipeline.cpp src/pipeline.cpp)
target_include_directories(cinderpipe_tests PRIVATE include)
add_test(NAME pipeline_parser COMMAND cinderpipe_tests)
