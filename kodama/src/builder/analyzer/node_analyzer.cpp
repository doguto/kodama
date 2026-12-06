#include "builder/analyzer/node_analyzer.hpp"

#include "builder/analyzer/control_specification.hpp"
#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/control_analyzer.hpp"
#include "builder/analyzer/node/decorator_analyzer.hpp"
#include "builder/analyzer/node/if_else_analyzer.hpp"
#include "builder/analyzer/node/if_analyzer.hpp"
#include "builder/analyzer/node/registered_node_analyzer.hpp"
#include "builder/analyzer/node/script_analyzer.hpp"
#include "builder/analyzer/node/subtree_analyzer.hpp"
#include "builder/analyzer/node/switch_analyzer.hpp"

namespace kodama::builder {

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
  if (element.name == "Script") return ScriptAnalyzer(context_).analyze(element, name);
  if (element.name == "If" || element.name == "While") return IfAnalyzer(context_).analyze(element, name);
  if (element.name == "IfElse") return IfElseAnalyzer(context_).analyze(element, name);

  if (element.name == "ReactiveSequence" || element.name == "ReactiveFallback") {
    fail(element, "<" + element.name + "> was removed: guard the work with <While if=\"...\"> (conditions are called inside the expression)");
  }
  if (element.name == "Condition") fail(element, "<Condition> was removed: use <If if=\"...\" else=\"Failure\"> around the work instead");
  if (element.name == "Precondition") fail(element, "<Precondition> was removed: use <If if=\"...\" else=\"Failure\">");

  if (element.name == "Tree" || element.name == "Kodama" || element.name == "Variable") {
    fail(element, "<" + element.name + "> is not allowed here");
  }

  return RegisteredNodeAnalyzer(context_).analyze(element, name);
}

}  // namespace kodama::builder
