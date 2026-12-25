#pragma once
#include <memory>

#include "builder/analyzer/tree_context.hpp"
#include "builder/ir/node.hpp"
#include "builder/parser/xml_element.hpp"

namespace kodama::builder {

// <ParallelAll max_failures>
class ParallelAllAnalyzer {
 public:
  explicit ParallelAllAnalyzer(TreeContext& context) : context_(context) {}

  std::unique_ptr<ir::Node> analyze(const xml::Element& element) const;

 private:
  TreeContext& context_;
};

}  // namespace kodama::builder
