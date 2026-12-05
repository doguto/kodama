#include "builder/analyzer/node/if_else_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> IfElseAnalyzer::analyze(const xml::Element& element, const std::string& name) {
  allow_attributes(element, {"if"});
  if (element.children.size() != 2) fail(element, "<IfElse> must have exactly two children (then and else)");

  auto out = std::make_unique<ir::Control>();
  out->name = name;
  out->location = element.location;
  out->kind = Kind::IfElse;
  out->cases.push_back(ScriptBuilder(context_).code(element, "if", true));
  for (auto& child : element.children) out->children.push_back(NodeAnalyzer(context_).analyze(child));
  return out;
}

}  // namespace kodama::builder
