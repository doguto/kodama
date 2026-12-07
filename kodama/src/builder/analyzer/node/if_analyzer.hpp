#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir.hpp"
#include "builder/parser/xml.hpp"

namespace kodama::builder {

// <If if else> と <While if else loop_count>。else の既定は If が Success、While が Failure。loop_count の既定は -1（無限）
class IfAnalyzer {
 public:
  explicit IfAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element);

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
