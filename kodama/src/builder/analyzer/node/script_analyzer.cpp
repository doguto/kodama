#include "builder/analyzer/node/script_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/script_builder.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ScriptAnalyzer::analyze(const xml::Element& element) const {
  check_attributes(element, {"code"});
  if (!element.children.empty()) fail(element, "<Script> must not have children");

  auto ir_script = std::make_unique<ir::Script>();
  ir_script->name = element.name;
  ir_script->location = element.location;
  ir_script->statements = ScriptBuilder(context_).build_script(element);
  context_.usage.scripts.push_back(&ir_script->statements);
  return ir_script;
}

}  // namespace kodama::builder
