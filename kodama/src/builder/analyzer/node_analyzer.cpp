#include "builder/analyzer/node_analyzer.hpp"

#include <regex>

#include "builder/analyzer/control_specification.hpp"
#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/control_analyzer.hpp"
#include "builder/analyzer/node/decorator_analyzer.hpp"
#include "builder/analyzer/node/if_else_analyzer.hpp"
#include "builder/analyzer/node/precondition_analyzer.hpp"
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

  // Switch と SwitchN（N は数字）。SwitchLight など、Switch で始まる登録ノードは含めない
  static const std::regex switch_pattern("Switch[0-9]*");
  if (std::regex_match(element.name, switch_pattern)) return SwitchAnalyzer(context_).analyze(element, name);
  if (element.name == "Script" || element.name == "Condition") return ScriptAnalyzer(context_).analyze(element, name);
  if (element.name == "Precondition" || element.name == "If") return PreconditionAnalyzer(context_).analyze(element, name);
  if (element.name == "IfElse") return IfElseAnalyzer(context_).analyze(element, name);

  if (element.name == "Tree" || element.name == "Kodama" || element.name == "Variable") {
    fail(element, "<" + element.name + "> is not allowed here");
  }

  return RegisteredNodeAnalyzer(context_).analyze(element, name);
}

}  // namespace kodama::builder
