# kodama_check_trees(<target> FILES <a.xml> ...)
#   ビルド時に定義ファイルの構文と構造を検査する。誤りがあれば <target> のビルドが失敗する。
#   FILES は build に一緒に渡すファイルの集まり。SubTree はファイルをまたいで引ける。
#   別々に build する集まりは、呼び出しを分ける。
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
  # 同じ target に何度呼んでもよいように、呼び出しごとに番号を振る
  get_property(count TARGET ${target} PROPERTY KODAMA_CHECK_COUNT)
  if(NOT count)
    set(count 0)
  endif()
  math(EXPR count "${count} + 1")
  set_property(TARGET ${target} PROPERTY KODAMA_CHECK_COUNT ${count})
  set(check_name "${target}_kodama_check_${count}")
  set(stamp "${CMAKE_CURRENT_BINARY_DIR}/kodama_check/${check_name}.stamp")
  # Makefile ジェネレータは OUTPUT のディレクトリを作らない
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/kodama_check")
  add_custom_command(
    OUTPUT "${stamp}"
    COMMAND ${tool} ${files}
    COMMAND ${CMAKE_COMMAND} -E touch "${stamp}"
    DEPENDS ${files} ${tool}
    COMMENT "kodama: checking tree definitions for ${target}"
    VERBATIM)
  add_custom_target(${check_name} DEPENDS "${stamp}")
  add_dependencies(${target} ${check_name})
endfunction()
