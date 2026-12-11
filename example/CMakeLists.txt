cmake_minimum_required(VERSION 3.16)
project(kodama_example LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(NOT TARGET kodama::kodama)
  find_package(kodama 0.2 QUIET)
endif()
if(NOT TARGET kodama::kodama)
  set(KODAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../kodama ${CMAKE_CURRENT_BINARY_DIR}/kodama)
endif()

add_executable(delivery_robot src/main.cpp)
target_link_libraries(delivery_robot PRIVATE kodama::kodama)
target_compile_options(delivery_robot PRIVATE -Wall -Wextra)
kodama_check_trees(delivery_robot FILES trees/main.xml trees/pick_up.xml trees/recharge.xml)
