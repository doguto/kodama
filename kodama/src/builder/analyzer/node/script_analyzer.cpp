#include "builder/analyzer/node/script_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/script_builder.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ScriptAnalyzer::analyze(const xml::Element& element, const std::string& name) {
  allow_attributes(element, {"code"});
  if (!element.children.empty()) fail(element, "<Script> must not have children");

  auto out = std::make_unique<ir::Script>();
  out->name = name;
  out->location = element.location;
  out->code = ScriptBuilder(context_).code(element, "code", false);
  return out;
}

}  // namespace kodama::builder
