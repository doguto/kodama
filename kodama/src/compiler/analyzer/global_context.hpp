#pragma once
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "compiler/analyzer/literal_reader.hpp"
#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// ツリーを1回解析した結果。呼び出し側はこれを複製し、キーを付け替えて埋め込む。
// キーはこのツリーでの名前で、呼び出し先の非公開キーは "呼び出し名#n/key"、根に求めるキーは "@key"
struct AnalyzedTree {
  ir::Signature signature;

  // SubTree は展開済み
  std::unique_ptr<ir::Node> root;

  // 配下の SubTree のものも含めた、使用する BlackBoard Key の一覧
  std::map<std::string, ir::Signature::Key, std::less<>> keys;

  // 自分の <Variable> と、非公開キーになった呼び出し先の変数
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

  // 解析を終えたツリー。SubTree に当たったときに呼び出し先が加わる
  std::map<std::string, AnalyzedTree, std::less<>> trees;

  // 解析中のツリーの id の並び。再帰呼び出しを見つけるのに使う
  std::vector<std::string> call_stack;

  LiteralReader literals;
};

}  // namespace kodama::analyzer
