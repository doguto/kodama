cmake_minimum_required(VERSION 3.16)
project(kodama_bench_micro LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# 比べたい kodama のソースを指す（既定はこのリポジトリ）。別の作業ツリーを指せば、同じケースで前後を比べられる
set(KODAMA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../kodama" CACHE PATH "kodama source directory")
set(KODAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${KODAMA_DIR} kodama)

add_executable(bench_micro main.cpp)
target_link_libraries(bench_micro PRIVATE kodama::kodama)
target_compile_features(bench_micro PRIVATE cxx_std_20)
target_compile_definitions(bench_micro PRIVATE ROBOT_XML="${CMAKE_CURRENT_SOURCE_DIR}/../trees/kodama/scenarios/robot.xml")
