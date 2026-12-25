#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/component_registry.hpp"
#include "builder/ir/node.hpp"
#include "builder/ir/port.hpp"
#include "builder/parser/xml_parser.hpp"

namespace kodama::builder {

// ComponentRegistry に登録する種別。子が無ければアクション・条件、子があれば独自デコレータか独自の制御ノード
class RegisteredNodeAnalyzer {
 public:
  explicit RegisteredNodeAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

 private:
  // schema が nullptr なら未登録の種別で、ポートの型は検査しない
  ir::Ports analyze_ports(const xml::Element& element, const ComponentSchema* schema) const;

  void check_port(const xml::Element& element, const ComponentSchema::Port& port, const ir::Argument& argument) const;

  static void check_child_count(const xml::Element& element, ComponentCategory category);

  TreeContext& context_;
};

}  // namespace kodama::builder
