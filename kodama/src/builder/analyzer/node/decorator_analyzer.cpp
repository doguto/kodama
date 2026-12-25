#include "builder/analyzer/node/decorator_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> DecoratorAnalyzer::analyze(const xml::Element& element) const {
  check_attributes(element, {});
  return std::make_unique<ir::Decorator>(element.name, element.location, kind_, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
