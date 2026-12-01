cmake_minimum_required(VERSION 3.16)
project(kodama VERSION 0.1.0 LANGUAGES CXX)

option(KODAMA_BUILD_TESTS "Build kodama tests" ON)

# header-only core: no ROS dependency
add_library(kodama INTERFACE)
add_library(kodama::kodama ALIAS kodama)
target_include_directories(kodama INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(kodama INTERFACE cxx_std_20)
find_package(Threads REQUIRED)
target_link_libraries(kodama INTERFACE Threads::Threads)

if(KODAMA_BUILD_TESTS)
  enable_testing()
  add_executable(kodama_test_core test/test_core.cpp)
  target_link_libraries(kodama_test_core PRIVATE kodama)
  target_compile_options(kodama_test_core PRIVATE -Wall -Wextra)
  add_test(NAME kodama_test_core COMMAND kodama_test_core)
  add_executable(kodama_test_reference_fuzz test/test_reference_fuzz.cpp)
  target_link_libraries(kodama_test_reference_fuzz PRIVATE kodama)
  add_test(NAME kodama_test_reference_fuzz COMMAND kodama_test_reference_fuzz 2000)
endif()


include(GNUInstallDirs)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS kodama EXPORT kodamaTargets)
install(EXPORT kodamaTargets NAMESPACE kodama:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/kodama)
include(CMakePackageConfigHelpers)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfig.cmake
  "include(CMakeFindDependencyMacro)\nfind_dependency(Threads)\ninclude(\"\${CMAKE_CURRENT_LIST_DIR}/kodamaTargets.cmake\")\n")
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/kodamaConfigVersion.cmake
  COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/kodamaConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/kodama)
