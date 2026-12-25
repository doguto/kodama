#include "builder/analyzer/node/script_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "builder/ir/script.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ScriptAnalyzer::analyze(const xml::Element& element) const {
  check_attributes(element, {"code"});
  if (!element.children.empty()) fail(element, "<Script> must not have children");

  return std::make_unique<ir::Script>(element.name, element.location, ScriptBuilder(context_).build_statements(element));
}

}  // namespace kodama::builder
