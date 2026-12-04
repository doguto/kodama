#pragma once
#include <memory>
#include <string>

#include "compiler/analyzer/scope.hpp"
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// 要素をタグで要素ごとの Analyzer に振り分ける。子の要素は各 Analyzer からここへ戻って再帰する
class NodeAnalyzer {
 public:
  explicit NodeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element, const Scope& scope, const std::string& path);

 private:
  TreeContext& context_;
};

}  // namespace kodama::analyzer
