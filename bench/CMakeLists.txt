cmake_minimum_required(VERSION 3.16)
project(kodama_bench LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ルートの CMakeLists.txt から読まれたときは kodama が追加済み
if(NOT TARGET kodama::kodama)
  set(KODAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../kodama ${CMAKE_CURRENT_BINARY_DIR}/kodama)
endif()

find_package(behaviortree_cpp REQUIRED)

add_executable(bench_compare
  src/main.cpp
  src/common/alloc_counter.cpp
  src/common/report.cpp
  src/engines/btcpp/tree.cpp
  src/engines/kodama/tree.cpp
  src/benchmarks/operations.cpp
  src/benchmarks/delivery.cpp
  src/benchmarks/robot.cpp
)
target_include_directories(bench_compare PRIVATE src)
target_link_libraries(bench_compare PRIVATE kodama::kodama BT::behaviortree_cpp)
target_compile_definitions(bench_compare PRIVATE NDEBUG BENCH_TREE_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/trees")
# 各ファイルは別々に build するので、1 つずつ検査する
foreach(tree_file
    trees/kodama/operations/traverse.xml
    trees/kodama/operations/resume.xml
    trees/kodama/operations/guard.xml
    trees/kodama/operations/port.xml
    trees/kodama/operations/lifecycle.xml
    trees/kodama/operations/decorator.xml
    trees/kodama/scenarios/delivery.xml
    trees/kodama/scenarios/robot.xml)
  kodama_check_trees(bench_compare FILES ${tree_file})
endforeach()
