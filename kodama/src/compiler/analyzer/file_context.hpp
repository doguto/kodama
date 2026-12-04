#pragma once
#include <map>
#include <string>
#include <vector>

#include "compiler/analyzer/literal_reader.hpp"
#include "compiler/analyzer/source_file.hpp"
#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"

namespace kodama::analyzer {

// ツリーを単体で検査した結果
struct TreeInfo {
  ir::Signature signature;
  std::vector<ir::Variable> variables;
};

// 1つの定義ファイルの解析を通して共有するもの
struct FileContext {
  const SourceFile& source;
  const NodeCatalog& catalog;

  // 登録されていない種別をエラーにし、すべてのキーの型を確定させる
  bool strict;

  // 単体の検査を終えたツリー。呼び出し先から順に埋まる
  std::map<std::string, TreeInfo, std::less<>> trees;

  // 検査中のツリーの id の並び。再帰呼び出しを見つけるのに使う
  std::vector<std::string> call_stack;

  LiteralReader literals;
};

}  // namespace kodama::analyzer
