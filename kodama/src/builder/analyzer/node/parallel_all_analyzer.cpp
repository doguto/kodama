#include "builder/analyzer/node/parallel_all_analyzer.hpp"

#include <cstdint>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/parallel_all.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ParallelAllAnalyzer::analyze(const xml::Element& element) const {
  int32_t max_failures = 1;
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name != "max_failures") fail_unknown_attribute(element, attribute_name);
    max_failures = require_integer(element, attribute_name, attribute_value);
  }

  require_children(element);
  const int32_t failure_threshold = resolve_threshold(element, max_failures, 1);

  return std::make_unique<ir::ParallelAll>(
      element.name, element.location, failure_threshold, NodeAnalyzer(context_).analyze_children(element));
}

}  // namespace kodama::builder
