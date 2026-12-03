# kodama_check_trees(<target> FILES <a.xml> ...)
#   ビルド時に定義ファイルの構文と構造を検査する。誤りがあれば <target> のビルドが失敗する。
#   ファイルは実行時に TreeFile で読む（インストールは呼び出し側で行う）。
function(kodama_check_trees target)
  cmake_parse_arguments(ARGUMENT "" "" "FILES" ${ARGN})
  if(NOT ARGUMENT_FILES)
    message(FATAL_ERROR "kodama_check_trees: FILES is required")
  endif()
  if(TARGET kodama_check)
    set(tool kodama_check)
  else()
    set(tool kodama::kodama_check)
  endif()
  set(files "")
  foreach(file ${ARGUMENT_FILES})
    get_filename_component(absolute_path "${file}" ABSOLUTE)
    list(APPEND files "${absolute_path}")
  endforeach()
  set(stamp "${CMAKE_CURRENT_BINARY_DIR}/kodama_check/${target}.stamp")
  # Makefile ジェネレータは OUTPUT のディレクトリを作らない
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/kodama_check")
  add_custom_command(
    OUTPUT "${stamp}"
    COMMAND ${tool} ${files}
    COMMAND ${CMAKE_COMMAND} -E touch "${stamp}"
    DEPENDS ${files} ${tool}
    COMMENT "kodama: checking tree definitions for ${target}"
    VERBATIM)
  add_custom_target(${target}_kodama_check DEPENDS "${stamp}")
  add_dependencies(${target} ${target}_kodama_check)
endfunction()
