#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::builder {

// <If if else> と <While if else>。else の既定は If が Success、While が Failure
class IfAnalyzer {
 public:
  explicit IfAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element, const std::string& name);

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
