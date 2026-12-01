#pragma once
#include <string>

#include "kodama/tree/tree_file.hpp"

namespace kodama::codegen {

struct Options {
  std::string ns = "kodama_trees";
  std::string header_name = "kodama_trees.hpp";  // source が #include する名前
  std::string dev_path;  // 空なら本番ビルド（TreeDef を C++ に埋め込む）。それ以外は実行時にこのファイルを読む
};

struct Output {
  std::string header, source;
};

// どちらのモードでも同じヘッダを出す:
//   NS::get(id) / NS::main_id() / NS::make(id, registry, bb) -> HotTree
Output generate(const TreeFile& file, const Options& opt);

}  // namespace kodama::codegen
