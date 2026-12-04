cmake_minimum_required(VERSION 3.16)
project(kodama_workspace LANGUAGES CXX)

option(KODAMA_BUILD_EXAMPLE "Build kodama example" ON)
option(KODAMA_BUILD_BENCH "Build kodama benchmark (requires behaviortree_cpp)" OFF)

enable_testing()
add_subdirectory(kodama)

if(KODAMA_BUILD_EXAMPLE)
  add_subdirectory(example)
endif()

if(KODAMA_BUILD_BENCH)
  add_subdirectory(bench)
endif()
