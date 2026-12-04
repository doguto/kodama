cmake_minimum_required(VERSION 3.16)
project(kodama_example LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# kodama はリポジトリ内のものを使う（インストール済みなら find_package(kodama REQUIRED) に置き換える）
# ルートの CMakeLists.txt から読まれたときは kodama が追加済み
if(NOT TARGET kodama::kodama)
  set(KODAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../kodama ${CMAKE_CURRENT_BINARY_DIR}/kodama)
endif()

add_executable(delivery_robot src/main.cpp)
target_link_libraries(delivery_robot PRIVATE kodama::kodama)
target_compile_options(delivery_robot PRIVATE -Wall -Wextra)
kodama_check_trees(delivery_robot FILES trees/delivery.xml)
