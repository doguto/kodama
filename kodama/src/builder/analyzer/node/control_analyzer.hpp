#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/control.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// <Sequence> / <SequenceWithMemory> / <Fallback>。子を1つ以上持ち、属性の無い制御ノード
class ControlAnalyzer {
 public:
  ControlAnalyzer(TreeContext& context, const ir::ControlKind kind) : context_(context), kind_(kind) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

 private:
  TreeContext& context_;
  ir::ControlKind kind_;
};

}  // namespace kodama::builder
