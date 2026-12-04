#include "compiler/analyzer/variable_analyzer.hpp"

#include <map>

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/key_type.hpp"
#include "compiler/helper/key_notation_helper.hpp"

namespace kodama::analyzer {

using xml::Element;

namespace {

const std::map<std::string_view, script::Type, std::less<>> variable_types = {
    {"int", script::Type::Integer},
    {"float", script::Type::Float},
    {"bool", script::Type::Boolean},
    {"string", script::Type::String},
};

}  // namespace

void VariableAnalyzer::analyze(const Element& element) {

  ir::Variable variable;
  variable.location = element.location;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "name") {
      variable.name = attribute_value;
    } else if (attribute_name == "type") {
      auto type = variable_types.find(attribute_value);
      if (type == variable_types.end()) fail(element, "<Variable> type must be int, float, bool or string");

      variable.type = type->second;
    } else if (attribute_name == "initial_value") {
      variable.initial_value = attribute_value;
    } else {
      fail(element, "<Variable> has no attribute '" + attribute_name + "'");
    }
  }

  if (variable.name.empty()) fail(element, "<Variable> requires 'name'");
  if (is_root_key(variable.name)) fail(element, at_message);
  if (variable.type == script::Type::Unknown) fail(element, "<Variable> requires 'type'");
  if (!element.children.empty()) fail(element, "<Variable> must not have children");

  for (auto& other : context_.variables) {
    if (other.name == variable.name) fail(element, "duplicate <Variable " + variable.name + ">");
  }

  if (variable.initial_value) {
    const std::string& initial_value = *variable.initial_value;
    if (!context_.global.literals.readable(canonical_type(variable.type), initial_value) ||
        (variable.type == script::Type::Boolean && initial_value != "true" && initial_value != "false")) {
      fail(element, "<Variable " + variable.name + "> initial_value '" + initial_value + "' is not a " + script::type_name(variable.type));
    }
  }

  context_.variables.push_back(std::move(variable));
}

}  // namespace kodama::analyzer
