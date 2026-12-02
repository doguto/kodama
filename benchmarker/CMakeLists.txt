cmake_minimum_required(VERSION 3.16)
project(kodama_bench CXX)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# kodama はリポジトリ内のものを使う（find_package(kodama) でも可）
if(NOT TARGET kodama::kodama)
  set(KODAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../kodama ${CMAKE_CURRENT_BINARY_DIR}/kodama)
endif()
find_package(behaviortree_cpp REQUIRED)
find_package(yaml-cpp REQUIRED)

add_executable(kodama-bench
  src/main.cpp
  src/convert/convert.cpp
  src/engines/btcpp.cpp
  src/engines/kodama.cpp
  src/model/model.cpp
  src/scenario/scenario.cpp
)
target_include_directories(kodama-bench PRIVATE src)
target_link_libraries(kodama-bench PRIVATE kodama::kodama BT::behaviortree_cpp yaml-cpp::yaml-cpp)
target_compile_options(kodama-bench PRIVATE -Wall -Wextra)
