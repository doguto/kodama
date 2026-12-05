#include "builder/analyzer/node_analyzer.hpp"

#include <algorithm>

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

namespace {

// Switch と SwitchN（N は数字）。SwitchLight など、Switch で始まる登録ノードは含めない
bool is_switch(const std::string& element_name) {
  if (element_name.rfind("Switch", 0) != 0) return false;
  if (element_name.size() == 6) return true;
  return std::all_of(element_name.begin() + 6, element_name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

}  // namespace

std::unique_ptr<ir::Node> NodeAnalyzer::analyze(const Element& element) {
  const std::string* given_name = element.get_attribute_value("name");
  const std::string name = given_name ? *given_name : element.name;

  if (element.name == "SubTree") return SubTreeAnalyzer(context_).analyze(element);

  if (const ControlSpecification* specification = control_specification(element.name)) {
    if (is_decorator(specification->kind)) return DecoratorAnalyzer(context_).analyze(element, *specification, name);
    return ControlAnalyzer(context_).analyze(element, *specification, name);
  }

  if (is_switch(element.name)) return SwitchAnalyzer(context_).analyze(element, name);
  if (element.name == "Script" || element.name == "Condition") return ScriptAnalyzer(context_).analyze(element, name);
  if (element.name == "Precondition" || element.name == "If") return PreconditionAnalyzer(context_).analyze(element, name);
  if (element.name == "IfElse") return IfElseAnalyzer(context_).analyze(element, name);

  if (element.name == "Tree" || element.name == "Kodama" || element.name == "Variable") {
    fail(element, "<" + element.name + "> is not allowed here");
  }

  return RegisteredNodeAnalyzer(context_).analyze(element, name);
}

}  // namespace kodama::builder
