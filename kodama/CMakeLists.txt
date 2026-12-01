cmake_minimum_required(VERSION 3.16)
project(kodama VERSION 0.1.0 LANGUAGES CXX)

option(KODAMA_BUILD_TESTS "Build kodama tests" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

add_library(kodama
  src/analysis.cpp
  src/builder.cpp
  src/codegen.cpp
  src/executor.cpp
  src/hot_tree.cpp
  src/inbox.cpp
  src/invalidation.cpp
  src/kind.cpp
  src/memo.cpp
  src/tree.cpp
  src/tree_file.cpp
  src/waker.cpp
  src/xml.cpp
)
add_library(kodama::kodama ALIAS kodama)
target_include_directories(kodama PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(kodama PUBLIC cxx_std_20)
target_compile_options(kodama PRIVATE -Wall -Wextra)
set_target_properties(kodama PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(kodama PUBLIC Threads::Threads)

add_executable(kodama_codegen tools/codegen_main.cpp)
add_executable(kodama::kodama_codegen ALIAS kodama_codegen)
target_link_libraries(kodama_codegen PRIVATE kodama)
include(cmake/kodamaTrees.cmake)

if(KODAMA_BUILD_TESTS)
  enable_testing()
  foreach(t builder ports executor threading tree_file hot_tree)
    add_executable(kodama_test_${t} test/test_${t}.cpp)
    target_link_libraries(kodama_test_${t} PRIVATE kodama)
    target_compile_options(kodama_test_${t} PRIVATE -Wall -Wextra)
    add_test(NAME ${t} COMMAND kodama_test_${t})
  endforeach()
  add_executable(kodama_test_reference_fuzz test/test_reference_fuzz.cpp)
  target_link_libraries(kodama_test_reference_fuzz PRIVATE kodama)
  add_test(NAME reference_fuzz COMMAND kodama_test_reference_fuzz 2000)
  target_compile_definitions(kodama_test_tree_file PRIVATE KODAMA_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test")
  target_compile_definitions(kodama_test_hot_tree PRIVATE KODAMA_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test")

  # 同じ XML から本番ビルドと開発ビルドの両方を生成して一致を確認する
  add_executable(kodama_test_codegen_prod test/test_codegen.cpp)
  kodama_add_trees(kodama_test_codegen_prod FILE test/data/robot.xml NAMESPACE prod_trees)
  add_executable(kodama_test_codegen_dev test/test_codegen.cpp)
  set(_dev ${KODAMA_DEV_BUILD})
  set(KODAMA_DEV_BUILD ON)
  kodama_add_trees(kodama_test_codegen_dev FILE test/data/robot.xml NAMESPACE dev_trees)
  set(KODAMA_DEV_BUILD ${_dev})
  target_compile_definitions(kodama_test_codegen_prod PRIVATE TREES=prod_trees TREES_HPP="prod_trees.hpp"
    KODAMA_TEST_XML="${CMAKE_CURRENT_SOURCE_DIR}/test/data/robot.xml")
  target_compile_definitions(kodama_test_codegen_dev PRIVATE TREES=dev_trees TREES_HPP="dev_trees.hpp"
    KODAMA_TEST_XML="${CMAKE_CURRENT_SOURCE_DIR}/test/data/robot.xml")
  add_test(NAME codegen_prod COMMAND kodama_test_codegen_prod)
  add_test(NAME codegen_dev COMMAND kodama_test_codegen_dev)
endif()

include(GNUInstallDirs)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS kodama kodama_codegen EXPORT kodamaTargets
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(EXPORT kodamaTargets NAMESPACE kodama:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/kodama)
include(CMakePackageConfigHelpers)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfig.cmake
  "include(CMakeFindDependencyMacro)\nfind_dependency(Threads)\ninclude(\"\${CMAKE_CURRENT_LIST_DIR}/kodamaTargets.cmake\")\n")
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/kodamaConfigVersion.cmake COMPATIBILITY SameMinorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/kodama)

include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/kodamaConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/kodama)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/kodamaConfigVersion.cmake COMPATIBILITY SameMinorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfigVersion.cmake
  cmake/kodamaTrees.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/kodama)
