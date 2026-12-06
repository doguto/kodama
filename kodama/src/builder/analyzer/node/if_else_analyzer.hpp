#pragma once
#include <memory>
#include <string>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir.hpp"
#include "builder/parser/xml.hpp"

namespace kodama::builder {

// <IfElse if>。子は真のときと偽のときの 2 つ
class IfElseAnalyzer {
 public:
  explicit IfElseAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element);

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
