#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "compiler/analyzer/literal_reader.hpp"
#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// ツリーを単体で検査した結果
struct TreeInfo {
  ir::Signature signature;
  std::vector<ir::Variable> variables;
};

// Analyzer::analyze() 1回の解析全体で共有するもの
struct GlobalContext {
  GlobalContext(const NodeCatalog& catalog, bool strict) : catalog(catalog), strict(strict) {}

  // 見つからなければ at の位置でエラー
  const xml::Element& tree(std::string_view id, const xml::Element& at) const;

  const NodeCatalog& catalog;

  // 登録されていない種別をエラーにし、すべてのキーの型を確定させる
  bool strict;

  // すべての定義ファイルの <Tree>。id はファイルをまたいで一意
  std::map<std::string, const xml::Element*, std::less<>> definitions;

  // 単体の検査を終えたツリー。呼び出し先から順に埋まる
  std::map<std::string, TreeInfo, std::less<>> trees;

  // 検査中のツリーの id の並び。再帰呼び出しを見つけるのに使う
  std::vector<std::string> call_stack;

  LiteralReader literals;
};

}  // namespace kodama::analyzer
