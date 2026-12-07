cmake_minimum_required(VERSION 3.16)
project(kodama VERSION 1.0.0 LANGUAGES CXX)

option(KODAMA_BUILD_TESTS "Build kodama tests" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

add_library(kodama
  src/blackboard/blackboard.cpp
  src/blackboard/slot.cpp
  src/builder/analyzer/analyzer.cpp
  src/builder/analyzer/control_specification.cpp
  src/builder/analyzer/diagnostics.cpp
  src/builder/analyzer/key_type.cpp
  src/builder/analyzer/literal_reader.cpp
  src/builder/analyzer/node/control_analyzer.cpp
  src/builder/analyzer/node/decorator_analyzer.cpp
  src/builder/analyzer/node/if_analyzer.cpp
  src/builder/analyzer/node/if_else_analyzer.cpp
  src/builder/analyzer/node/registered_node_analyzer.cpp
  src/builder/analyzer/node/script_analyzer.cpp
  src/builder/analyzer/node/subtree_analyzer.cpp
  src/builder/analyzer/node/switch_analyzer.cpp
  src/builder/analyzer/node_analyzer.cpp
  src/builder/analyzer/node_remapper.cpp
  src/builder/analyzer/scope.cpp
  src/builder/analyzer/script_builder.cpp
  src/builder/analyzer/script_literal.cpp
  src/builder/analyzer/signature_builder.cpp
  src/builder/analyzer/tree_analyzer.cpp
  src/builder/analyzer/variable_analyzer.cpp
  src/builder/catalog.cpp
  src/builder/generator/flat_tree.cpp
  src/builder/generator/generator.cpp
  src/builder/helper/expression_helper.cpp
  src/builder/helper/key_notation_helper.cpp
  src/builder/helper/location_helper.cpp
  src/builder/helper/replace_node_helper.cpp
  src/builder/ir.cpp
  src/builder/ir_dump.cpp
  src/builder/kind.cpp
  src/builder/optimizer/constant_child_optimizer.cpp
  src/builder/optimizer/constant_leaf_optimizer.cpp
  src/builder/optimizer/expired_timeout_optimizer.cpp
  src/builder/optimizer/flatten_optimizer.cpp
  src/builder/optimizer/literal_branch_optimizer.cpp
  src/builder/optimizer/literal_case_optimizer.cpp
  src/builder/optimizer/literal_condition_optimizer.cpp
  src/builder/optimizer/optimizer.cpp
  src/builder/optimizer/script_fold_optimizer.cpp
  src/builder/optimizer/script_merge_optimizer.cpp
  src/builder/optimizer/single_child_optimizer.cpp
  src/builder/optimizer/slot_layout_optimizer.cpp
  src/builder/optimizer/status_map_optimizer.cpp
  src/builder/optimizer/transparent_decorator_optimizer.cpp
  src/builder/parser/xml.cpp
  src/builder/tree_builder.cpp
  src/builder/type_name.cpp
  src/builtin/action/script_action.cpp
  src/builtin/action/sleep_action.cpp
  src/builtin/control/fallback_node.cpp
  src/builtin/control/if_else_node.cpp
  src/builtin/control/parallel_all_node.cpp
  src/builtin/control/parallel_node.cpp
  src/builtin/control/sequence_node.cpp
  src/builtin/control/switch_node.cpp
  src/builtin/decorator/delay_node.cpp
  src/builtin/decorator/force_failure_node.cpp
  src/builtin/decorator/force_success_node.cpp
  src/builtin/decorator/if_node.cpp
  src/builtin/decorator/inverter_node.cpp
  src/builtin/decorator/keep_running_until_failure_node.cpp
  src/builtin/decorator/repeat_node.cpp
  src/builtin/decorator/retry_node.cpp
  src/builtin/decorator/timeout_node.cpp
  src/builtin/decorator/while_node.cpp
  src/component/component.cpp
  src/component/context.cpp
  src/core/location.cpp
  src/runtime/action.cpp
  src/runtime/inbox.cpp
  src/runtime/node.cpp
  src/runtime/strand.cpp
  src/runtime/tree.cpp
  src/runtime/waker.cpp
  src/script/ast.cpp
  src/script/check.cpp
  src/script/compiler.cpp
  src/script/lexer.cpp
  src/script/parser.cpp
  src/script/slot_kind.cpp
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
  target_include_directories(kodama_test_reference_fuzz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  add_test(NAME reference_fuzz COMMAND kodama_test_reference_fuzz 2000)

  add_test(NAME check_ok COMMAND kodama_check ${CMAKE_CURRENT_SOURCE_DIR}/test/data/robot.xml)
  add_test(NAME check_bad COMMAND kodama_check ${CMAKE_CURRENT_SOURCE_DIR}/test/data/broken.xml)
  set_tests_properties(check_bad PROPERTIES WILL_FAIL TRUE)
  add_test(NAME check_split COMMAND kodama_check
    ${CMAKE_CURRENT_SOURCE_DIR}/test/data/split/main.xml ${CMAKE_CURRENT_SOURCE_DIR}/test/data/split/approach.xml)
  # 呼び出し先のファイルを渡さなければ、SubTree が見つからない
  add_test(NAME check_split_missing COMMAND kodama_check ${CMAKE_CURRENT_SOURCE_DIR}/test/data/split/main.xml)
  set_tests_properties(check_split_missing PROPERTIES WILL_FAIL TRUE)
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
