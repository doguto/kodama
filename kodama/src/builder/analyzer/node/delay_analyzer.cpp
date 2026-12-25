#include "builder/analyzer/node/delay_analyzer.hpp"

#include <cstdint>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/delay.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> DelayAnalyzer::analyze(const xml::Element& element) const {
  const int32_t milliseconds = read_parameter(element, "milliseconds", "delay_msec");
  return std::make_unique<ir::Delay>(element.name, element.location, milliseconds, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
