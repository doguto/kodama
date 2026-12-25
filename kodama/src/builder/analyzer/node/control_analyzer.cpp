#include "builder/analyzer/node/control_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ControlAnalyzer::analyze(const xml::Element& element) const {
  check_attributes(element, {});
  require_children(element);

  return std::make_unique<ir::Control>(element.name, element.location, kind_, NodeAnalyzer(context_).analyze_children(element));
}

}  // namespace kodama::builder
