#include "compiler/analyzer/node/control_analyzer.hpp"

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/node_analyzer.hpp"

namespace kodama::analyzer {

std::unique_ptr<ir::Node> ControlAnalyzer::analyze(
    const xml::Element& element, const ControlSpecification& specification, const Scope& scope, const std::string& path, const std::string& name) {
  const ControlParameters parameters = read_parameters(element, specification);
  if (element.children.empty()) fail(element, "<" + element.name + "> must have at least one child");

  auto out = std::make_unique<ir::Control>();
  out->name = name;
  out->location = element.location;
  out->kind = specification.kind;
  out->parameter = parameters.first;
  out->second_parameter = parameters.second;
  for (auto& child : element.children) out->children.push_back(NodeAnalyzer(context_).analyze(child, scope, path));
  return out;
}

}  // namespace kodama::analyzer
