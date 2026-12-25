#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

class IfAnalyzer {
 public:
  explicit IfAnalyzer(TreeContext& context) : context_(context) {}

  // <If if else>。else の既定は Success
  std::unique_ptr<ir::Node> analyze_if(const xml::Element& element) const;

  // <While if else loop_count>。else の既定は Failure、loop_count の既定は -1（無限）
  std::unique_ptr<ir::Node> analyze_while(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
