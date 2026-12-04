#pragma once
#include <memory>
#include <string>

#include "compiler/analyzer/tree_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// <SubTree id>。引数を呼び出し先のシグネチャと照らし合わせ、呼び出し先の展開済みの木を複製して埋め込む。
// 呼び出し先がまだ解析されていなければ、ここで解析する
class SubTreeAnalyzer {
 public:
  explicit SubTreeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element);

 private:
  void check(const xml::Element& element, const std::string& id, const ir::Signature& callee);

  // 非公開キーの接頭辞とノード名には、name（無ければ id）を使う
  std::unique_ptr<ir::Node> inline_callee(
      const xml::Element& element, const std::string& id, const std::string& name, const AnalyzedTree& callee);

  void add_root_key(const std::string& key, const ir::Signature::Key& entry, Location location);

  TreeContext& context_;
};

}  // namespace kodama::analyzer
