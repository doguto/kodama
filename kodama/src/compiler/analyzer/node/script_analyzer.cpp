#include "compiler/analyzer/node/script_analyzer.hpp"

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/script_builder.hpp"

namespace kodama::analyzer {

std::unique_ptr<ir::Node> ScriptAnalyzer::analyze(const xml::Element& element, const Scope& scope, const std::string& name) {
  const bool is_condition = element.name == "Condition";
  const char* key = is_condition ? "if" : "code";

  allow_attributes(element, {key});
  if (!element.children.empty()) fail(element, "<" + element.name + "> must not have children");

  auto out = std::make_unique<ir::Script>();
  out->name = name;
  out->location = element.location;
  out->code = ScriptBuilder(context_).code(element, key, is_condition, scope);
  return out;
}

}  // namespace kodama::analyzer
