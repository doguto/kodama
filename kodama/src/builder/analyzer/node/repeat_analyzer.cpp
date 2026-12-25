#include "builder/analyzer/node/repeat_analyzer.hpp"

#include <cstdint>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/repeat.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> RepeatAnalyzer::analyze(const xml::Element& element) const {
  const int32_t cycles = read_parameter(element, "cycles", "num_cycles");
  return std::make_unique<ir::Repeat>(element.name, element.location, cycles, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
