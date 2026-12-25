#pragma once
#include <memory>
#include <vector>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// 要素をタグで要素ごとの Analyzer に振り分ける。子の要素は各 Analyzer からここへ戻って再帰する
class NodeAnalyzer {
 public:
  explicit NodeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

  // 子がちょうど1つでなければエラー
  std::unique_ptr<ir::Node> analyze_only_child(const xml::Element& element) const;

  std::vector<std::unique_ptr<ir::Node>> analyze_children(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
