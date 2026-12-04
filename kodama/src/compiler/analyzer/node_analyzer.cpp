#include "compiler/analyzer/node_analyzer.hpp"

#include "compiler/analyzer/control_specification.hpp"
#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/node/control_analyzer.hpp"
#include "compiler/analyzer/node/decorator_analyzer.hpp"
#include "compiler/analyzer/node/precondition_analyzer.hpp"
#include "compiler/analyzer/node/registered_node_analyzer.hpp"
#include "compiler/analyzer/node/script_analyzer.hpp"
#include "compiler/analyzer/node/subtree_analyzer.hpp"
#include "compiler/analyzer/node/switch_analyzer.hpp"

namespace kodama::analyzer {

using xml::Element;

std::unique_ptr<ir::Node> NodeAnalyzer::analyze(const Element& element) {
  const std::string* given_name = element.get_attribute_value("name");
  const std::string name = given_name ? *given_name : element.name;

  if (element.name == "SubTree") return SubTreeAnalyzer(context_).analyze(element);

  if (const ControlSpecification* specification = control_specification(element.name)) {
    if (is_decorator(specification->kind)) return DecoratorAnalyzer(context_).analyze(element, *specification, name);
    return ControlAnalyzer(context_).analyze(element, *specification, name);
  }

  if (element.name.rfind("Switch", 0) == 0) return SwitchAnalyzer(context_).analyze(element, name);
  if (element.name == "Script" || element.name == "Condition") return ScriptAnalyzer(context_).analyze(element, name);
  if (element.name == "Precondition") return PreconditionAnalyzer(context_).analyze(element, name);

  if (element.name == "Tree" || element.name == "Kodama" || element.name == "Variable") {
    fail(element, "<" + element.name + "> is not allowed here");
  }

  return RegisteredNodeAnalyzer(context_).analyze(element, name);
}

}  // namespace kodama::analyzer
