#include "compiler/analyzer/node/decorator_analyzer.hpp"

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/node_analyzer.hpp"

namespace kodama::analyzer {

std::unique_ptr<ir::Node> DecoratorAnalyzer::analyze(
    const xml::Element& element, const ControlSpecification& specification, const Scope& scope, const std::string& path, const std::string& name) {
  const ControlParameters parameters = read_parameters(element, specification);
  if (element.children.size() != 1) fail(element, "<" + element.name + "> must have exactly one child");

  auto out = std::make_unique<ir::Decorator>();
  out->name = name;
  out->location = element.location;
  out->kind = specification.kind;
  out->parameter = parameters.first;
  out->second_parameter = parameters.second;
  out->child = NodeAnalyzer(context_).analyze(element.children[0], scope, path);
  return out;
}

}  // namespace kodama::analyzer
