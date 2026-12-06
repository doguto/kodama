#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir.hpp"
#include "builder/parser/xml.hpp"

namespace kodama::builder {

// <SubTree id>。引数を呼び出し先のシグネチャと照らし合わせ、呼び出し先の展開済みの木を複製して埋め込む。
// 呼び出し先がまだ解析されていなければ、ここで解析する
class SubTreeAnalyzer {
 public:
  explicit SubTreeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element);

 private:
  void add_root_key(const std::string& key, const ir::Signature::Key& entry, Location location);

  TreeContext& context_;
};

}  // namespace kodama::builder
