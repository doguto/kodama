# FetchContent_Declare の SOURCE_SUBDIR に 3.18 が要る
cmake_minimum_required(VERSION 3.18)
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

# 他の BT ライブラリはコミットを固定して取得する. 取得済みのディレクトリを使うときは -DFETCHCONTENT_SOURCE_DIR_BT_CC=... などを渡す
include(FetchContent)
FetchContent_Declare(bt_cc
  GIT_REPOSITORY https://github.com/hit9/bt.cc.git
  GIT_TAG 2355947efcfa4cfeb0e68c7af319af6a3f6ad911
  SOURCE_SUBDIR none)
FetchContent_Declare(brain_tree
  GIT_REPOSITORY https://github.com/arvidsson/BrainTree.git
  GIT_TAG ff3bc1f0c882a58b1cdc337c4b2212d21abe01dd
  SOURCE_SUBDIR none)
FetchContent_Declare(beehive
  GIT_REPOSITORY https://github.com/cbush/beehive.git
  GIT_TAG b85c156530772ade115ee1a987c18246b7526fe2
  SOURCE_SUBDIR none)
# SOURCE_SUBDIR に存在しないディレクトリを指定し、取得だけを行う. bt.cc は共有ライブラリを作る設定なので、ここで静的にビルドする
FetchContent_MakeAvailable(bt_cc brain_tree beehive)

add_library(bt_cc STATIC ${bt_cc_SOURCE_DIR}/Source/bt.cc)
target_include_directories(bt_cc PUBLIC ${bt_cc_SOURCE_DIR}/Source)
target_compile_features(bt_cc PUBLIC cxx_std_20)

add_executable(bench_compare
  src/main.cpp
  src/common/alloc_counter.cpp
  src/scenarios/robot.cpp
  src/engines/btcpp/tree.cpp
  src/engines/btcpp/scenarios.cpp
  src/engines/kodama/tree.cpp
  src/engines/kodama/scenarios.cpp
  src/engines/bt_cc/tree.cpp
  src/engines/bt_cc/scenarios.cpp
  src/engines/brain_tree/tree.cpp
  src/engines/brain_tree/scenarios.cpp
  src/engines/beehive/tree.cpp
  src/engines/beehive/scenarios.cpp
)
target_include_directories(bench_compare PRIVATE src ${brain_tree_SOURCE_DIR} ${beehive_SOURCE_DIR}/include)
target_link_libraries(bench_compare PRIVATE kodama::kodama BT::behaviortree_cpp bt_cc)
target_compile_features(bench_compare PRIVATE cxx_std_20)
target_compile_definitions(bench_compare PRIVATE NDEBUG BENCH_TREE_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/trees")
# 各ファイルは別々に build するので、1 つずつ検査する
foreach(tree_file
    trees/kodama/operations/leaf.xml
    trees/kodama/operations/wide.xml
    trees/kodama/operations/depth.xml
    trees/kodama/operations/script.xml
    trees/kodama/operations/subtree.xml
    trees/kodama/scenarios/delivery.xml
    trees/kodama/scenarios/shooter.xml
    trees/kodama/scenarios/relay.xml
    trees/kodama/scenarios/collector.xml
    trees/kodama/scenarios/sorter.xml
    trees/kodama/scenarios/match.xml)
  kodama_check_trees(bench_compare FILES ${tree_file})
endforeach()
