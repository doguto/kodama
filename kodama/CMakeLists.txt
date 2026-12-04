cmake_minimum_required(VERSION 3.16)
project(kodama VERSION 0.1.0 LANGUAGES CXX)

option(KODAMA_BUILD_TESTS "Build kodama tests" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

add_library(kodama
  src/blackboard/blackboard.cpp
  src/compiler/analyzer/analyzer.cpp
  src/compiler/analyzer/control_specification.cpp
  src/compiler/analyzer/diagnostics.cpp
  src/compiler/analyzer/key_type.cpp
  src/compiler/analyzer/node/control_analyzer.cpp
  src/compiler/analyzer/node/decorator_analyzer.cpp
  src/compiler/analyzer/node/precondition_analyzer.cpp
  src/compiler/analyzer/node/registered_node_analyzer.cpp
  src/compiler/analyzer/node/script_analyzer.cpp
  src/compiler/analyzer/node/subtree_analyzer.cpp
  src/compiler/analyzer/node/switch_analyzer.cpp
  src/compiler/analyzer/node_analyzer.cpp
  src/compiler/analyzer/node_copier.cpp
  src/compiler/analyzer/scope.cpp
  src/compiler/analyzer/script_builder.cpp
  src/compiler/analyzer/script_literal.cpp
  src/compiler/analyzer/signature_builder.cpp
  src/compiler/analyzer/tree_analyzer.cpp
  src/compiler/analyzer/variable_analyzer.cpp
  src/compiler/catalog.cpp
  src/compiler/generator/generator.cpp
  src/compiler/generator/layout.cpp
  src/compiler/optimizer/rules/canonicalize_constant_leaves.cpp
  src/compiler/optimizer/rules/collapse_single_child.cpp
  src/compiler/optimizer/rules/flatten_nested_controls.cpp
  src/compiler/optimizer/rules/fold_constant_branches.cpp
  src/compiler/optimizer/rules/fold_decorator_into_condition.cpp
  src/compiler/optimizer/rules/fold_script_constants.cpp
  src/compiler/optimizer/rules/fuse_status_decorators.cpp
  src/compiler/optimizer/rules/merge_conditions.cpp
  src/compiler/optimizer/rules/prune_constant_children.cpp
  src/compiler/optimizer/rules/remove_transparent_decorators.cpp
  src/compiler/optimizer/rules/rule_helper.cpp
  src/compiler/optimizer/rules/standard_rules.cpp
  src/compiler/optimizer/slot_layout.cpp
  src/compiler/optimizer/tree_rewriter.cpp
  src/node/builtin.cpp
  src/runtime/executor.cpp
  src/runtime/inbox.cpp
  src/runtime/invalidation.cpp
  src/runtime/memo.cpp
  src/runtime/waker.cpp
  src/script/check.cpp
  src/script/fold.cpp
  src/script/parser.cpp
  src/script/program.cpp
  src/tree.cpp
  src/tree/kind.cpp
  src/tree_builder.cpp
  src/xml/xml.cpp
)
add_library(kodama::kodama ALIAS kodama)
target_include_directories(kodama PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
# 解析・生成の内部ヘッダ。テストと kodama_check も使う
target_include_directories(kodama PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(kodama PUBLIC cxx_std_20)
target_compile_options(kodama PRIVATE -Wall -Wextra)
set_target_properties(kodama PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(kodama PUBLIC Threads::Threads)

add_executable(kodama_check tools/check_main.cpp)
add_executable(kodama::kodama_check ALIAS kodama_check)
target_link_libraries(kodama_check PRIVATE kodama)
target_include_directories(kodama_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
include(cmake/kodamaTrees.cmake)

if(KODAMA_BUILD_TESTS)
  enable_testing()
  foreach(test_name analyzer generator optimizer ports executor threading script nodes)
    add_executable(kodama_test_${test_name} test/test_${test_name}.cpp)
    target_link_libraries(kodama_test_${test_name} PRIVATE kodama)
    target_include_directories(kodama_test_${test_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_options(kodama_test_${test_name} PRIVATE -Wall -Wextra)
    add_test(NAME ${test_name} COMMAND kodama_test_${test_name})
  endforeach()
  add_executable(kodama_test_reference_fuzz test/test_reference_fuzz.cpp)
  target_link_libraries(kodama_test_reference_fuzz PRIVATE kodama)
  add_test(NAME reference_fuzz COMMAND kodama_test_reference_fuzz 2000)

  add_test(NAME check_ok COMMAND kodama_check ${CMAKE_CURRENT_SOURCE_DIR}/test/data/robot.xml)
  add_test(NAME check_bad COMMAND kodama_check ${CMAKE_CURRENT_SOURCE_DIR}/test/data/broken.xml)
  set_tests_properties(check_bad PROPERTIES WILL_FAIL TRUE)
endif()

include(GNUInstallDirs)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS kodama kodama_check EXPORT kodamaTargets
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
