#pragma once
#include <memory>
#include <string>

#include "compiler/analyzer/tree_context.hpp"
#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// NodeCatalog に登録する種別。子が無ければアクション・条件、子が1つなら独自デコレータ
class RegisteredNodeAnalyzer {
 public:
  explicit RegisteredNodeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element, const std::string& name);

 private:
  // schema が nullptr なら未登録の種別で、ポートの型は検査しない
  ir::Ports ports(const xml::Element& element, const NodeSchema* schema);

  TreeContext& context_;
};

}  // namespace kodama::analyzer
