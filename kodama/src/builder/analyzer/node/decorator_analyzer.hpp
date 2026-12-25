#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/decorator.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// <Inverter> / <ForceSuccess> / <ForceFailure> / <KeepRunningUntilFailure>。属性の無いデコレータ
class DecoratorAnalyzer {
 public:
  DecoratorAnalyzer(TreeContext& context, const ir::DecoratorKind kind) : context_(context), kind_(kind) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

 private:
  TreeContext& context_;
  ir::DecoratorKind kind_;
};

}  // namespace kodama::builder
