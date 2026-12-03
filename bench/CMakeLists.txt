cmake_minimum_required(VERSION 3.16)
project(kodama_bench LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(KODAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../kodama ${CMAKE_CURRENT_BINARY_DIR}/kodama)

find_package(behaviortree_cpp REQUIRED)

add_executable(bench_compare
  src/main.cpp
  src/common/alloc_counter.cpp
  src/common/report.cpp
  src/engines/btcpp/nodes.cpp
  src/engines/btcpp/tree.cpp
  src/engines/kodama/nodes.cpp
  src/engines/kodama/tree.cpp
  src/scenarios/micro.cpp
  src/scenarios/robot_tree.cpp
)
target_include_directories(bench_compare PRIVATE src)
target_link_libraries(bench_compare PRIVATE kodama::kodama BT::behaviortree_cpp)
target_compile_definitions(bench_compare PRIVATE NDEBUG BENCH_TREE_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/trees")
kodama_check_trees(bench_compare FILES
  trees/kodama/width.xml
  trees/kodama/depth.xml
  trees/kodama/conditions.xml
  trees/kodama/single_nodes.xml
  trees/kodama/robot.xml
)
