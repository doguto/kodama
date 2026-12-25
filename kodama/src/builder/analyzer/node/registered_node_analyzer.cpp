#include "builder/analyzer/node/registered_node_analyzer.hpp"

#include <utility>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/key_notation.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/action.hpp"
#include "builder/ir/custom_control.hpp"
#include "builder/ir/custom_decorator.hpp"
#include "builder/type_name.hpp"

namespace kodama::builder {

using xml::Element;

std::unique_ptr<ir::Node> RegisteredNodeAnalyzer::analyze(const Element& element) const {
  const ComponentSchema* schema = context_.global.registry.find(element.name);
  if (!schema && context_.global.strict) fail(element, "unknown node type '" + element.name + "'");

  if (schema) check_child_count(element, schema->category);

  ir::Ports ports = analyze_ports(element, schema);
  if (element.children.empty()) return std::make_unique<ir::Action>(element.name, element.location, element.name, std::move(ports));

  // 未登録の種別は子の数で決める
  const bool is_decorator = schema ? schema->category == ComponentCategory::Decorator : element.children.size() == 1;
  if (is_decorator) {
    return std::make_unique<ir::CustomDecorator>(
        element.name, element.location, element.name, std::move(ports), NodeAnalyzer(context_).analyze_only_child(element));
  }
  return std::make_unique<ir::CustomControl>(
      element.name, element.location, element.name, std::move(ports), NodeAnalyzer(context_).analyze_children(element));
}

void RegisteredNodeAnalyzer::check_child_count(const Element& element, const ComponentCategory category) {
  const size_t child_count = element.children.size();

  switch (category) {
    case ComponentCategory::Condition:
      fail(element, "'" + element.name + "' is a condition: call it inside <If if=\"...\"> or <While if=\"...\">, e.g. if=\"" + element.name + "(...)\"");
    case ComponentCategory::Decorator:
      if (child_count == 0) fail(element, "'" + element.name + "' is a decorator and needs exactly one child");
      if (child_count > 1) fail(element, "<" + element.name + "> (a custom decorator) must have exactly one child");
      return;
    case ComponentCategory::Control:
      if (child_count == 0) fail(element, "'" + element.name + "' is a control node and needs at least one child");
      return;
    case ComponentCategory::Action:
    case ComponentCategory::SyncAction:
      if (child_count != 0) fail(element, "'" + element.name + "' is an action and cannot have a child");
      return;
  }
}

ir::Ports RegisteredNodeAnalyzer::analyze_ports(const Element& element, const ComponentSchema* schema) const {
  ir::Ports out;
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    ir::Argument argument = argument_of(attribute_value);
    const bool is_key = argument.form == ir::Argument::Form::Key;
    if (is_key && is_root_key(argument.text)) fail(element, root_key_message);

    if (schema) {
      const ComponentSchema::Port* port = schema->port(attribute_name);
      if (!port) fail(element, "<" + element.name + "> has no port '" + attribute_name + "'");
      check_port(element, *port, argument);
    } else if (is_key) {
      context_.usage.key_uses.push_back({argument.text, nullptr, element.location});
    }

    out.emplace_back(attribute_name, std::move(argument));
  }

  if (schema) {
    for (auto& port : schema->ports) {
      if (port.has_default || element.get_attribute_value(port.name)) continue;
      fail(element, "<" + element.name + "> requires port '" + port.name + "'");
    }

    // ReadonlyUse / Use は、属性に {key} と書いたポートと同じに扱う。SubTree に埋め込むときもほかのポートと同じく付け替わる。
    // '@' 付きは SubTree の引数の {@key} と同じく、どの深さからでも根のキーを指す
    for (auto& use : schema->uses) {
      add_use(context_.usage, use, element.location);
      out.emplace_back(use_port_name(use.key), ir::Argument{ir::Argument::Form::Key, use.key});
    }
  }

  return out;
}

void RegisteredNodeAnalyzer::check_port(const Element& element, const ComponentSchema::Port& port, const ir::Argument& argument) const {
  if (argument.form == ir::Argument::Form::Key) {
    context_.usage.key_uses.push_back({argument.text, port.type, element.location});
    if (port.output) context_.usage.written.insert(argument.text);
    return;
  }

  const std::string description = "port '" + port.name + "' of <" + element.name + ">";
  if (port.output) fail(element, description + " is an output and needs a {key}");
  context_.global.literals.check(element.location, description, *port.type, type_name(*port.type), argument.text);
}

}  // namespace kodama::builder
