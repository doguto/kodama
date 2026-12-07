#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "builder/catalog.hpp"
#include "builder/ir.hpp"
#include "builder/parser/xml.hpp"

namespace kodama::builder {

// NodeCatalog に登録する種別。子が無ければアクション・条件、子があれば独自デコレータか独自の制御ノード
class RegisteredNodeAnalyzer {
 public:
  explicit RegisteredNodeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element);

 private:
  // schema が nullptr なら未登録の種別で、ポートの型は検査しない
  ir::Ports ports(const xml::Element& element, const NodeSchema* schema);

  TreeContext& context_;
};

}  // namespace kodama::builder
