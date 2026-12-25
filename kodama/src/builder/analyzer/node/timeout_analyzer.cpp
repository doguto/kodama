#include "builder/analyzer/node/timeout_analyzer.hpp"

#include <cstdint>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/timeout.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> TimeoutAnalyzer::analyze(const xml::Element& element) const {
  const int32_t milliseconds = read_parameter(element, "milliseconds", "msec");
  return std::make_unique<ir::Timeout>(element.name, element.location, milliseconds, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
