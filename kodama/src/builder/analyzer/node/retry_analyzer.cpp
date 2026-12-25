#include "builder/analyzer/node/retry_analyzer.hpp"

#include <cstdint>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/retry.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> RetryAnalyzer::analyze(const xml::Element& element) const {
  const int32_t attempts = read_parameter(element, "attempts", "num_attempts");
  return std::make_unique<ir::Retry>(element.name, element.location, attempts, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
