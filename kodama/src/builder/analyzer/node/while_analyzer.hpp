#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// <While if else loop_count>。else の既定は Failure、loop_count の既定は -1（無限）
class WhileAnalyzer {
 public:
  explicit WhileAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
