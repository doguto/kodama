# kodama_add_trees(<target> FILE <trees.xml> [NAMESPACE <ns>])
#   <ns>.hpp（既定 kodama_trees.hpp）を生成して <target> に追加する。
#   KODAMA_DEV_BUILD=ON  : 実行時に XML を読み、更新を検知して作り直す（開発ビルド）
#   KODAMA_DEV_BUILD=OFF : TreeDef を C++ として埋め込む（本番ビルド）
#   どちらでもビルド時に XML の構文と構造を検査する。
option(KODAMA_DEV_BUILD "Load tree definitions at runtime with hot reload" OFF)

function(kodama_add_trees target)
  cmake_parse_arguments(A "" "FILE;NAMESPACE" "" ${ARGN})
  if(NOT A_FILE)
    message(FATAL_ERROR "kodama_add_trees: FILE is required")
  endif()
  if(NOT A_NAMESPACE)
    set(A_NAMESPACE kodama_trees)
  endif()
  get_filename_component(xml "${A_FILE}" ABSOLUTE)
  set(out "${CMAKE_CURRENT_BINARY_DIR}/kodama_gen/${target}")
  set(dev "")
  if(KODAMA_DEV_BUILD)
    set(dev --dev)
  endif()
  if(TARGET kodama_codegen)
    set(gen kodama_codegen)
  else()
    set(gen kodama::kodama_codegen)
  endif()
  add_custom_command(
    OUTPUT "${out}/${A_NAMESPACE}.stamp"
    BYPRODUCTS "${out}/${A_NAMESPACE}.hpp" "${out}/${A_NAMESPACE}.cpp"
    COMMAND ${gen} "${xml}" "${out}" ${A_NAMESPACE} ${dev}
    COMMAND ${CMAKE_COMMAND} -E touch "${out}/${A_NAMESPACE}.stamp"
    DEPENDS "${xml}" ${gen}
    COMMENT "kodama: ${A_FILE} -> ${A_NAMESPACE}"
    VERBATIM)
  set_source_files_properties("${out}/${A_NAMESPACE}.cpp" "${out}/${A_NAMESPACE}.hpp" PROPERTIES GENERATED TRUE)
  target_sources(${target} PRIVATE "${out}/${A_NAMESPACE}.stamp" "${out}/${A_NAMESPACE}.cpp")
  target_include_directories(${target} PUBLIC "${out}")
  target_link_libraries(${target} PUBLIC kodama::kodama)
endfunction()
