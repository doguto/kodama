#include "builder/analyzer/node/registered_node_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node_analyzer.hpp"
#include "builder/helper/key_notation_helper.hpp"
#include "builder/type_name.hpp"

namespace kodama::builder {

using xml::Element;

std::unique_ptr<ir::Node> RegisteredNodeAnalyzer::analyze(const Element& element) {
  const NodeSchema* schema = context_.global.catalog.find(element.name);
  if (!schema && context_.global.strict) fail(element, "unknown node type '" + element.name + "'");
  if (schema && schema->category == NodeCategory::Condition) {
    fail(element, "'" + element.name + "' is a condition: call it inside <If if=\"...\"> or <While if=\"...\">, e.g. if=\"" + element.name + "(...)\"");
  }

  const bool registered_decorator = schema && schema->category == NodeCategory::Decorator;
  const bool registered_control = schema && schema->category == NodeCategory::Control;

  if (element.children.empty()) {
    if (registered_decorator) fail(element, "'" + element.name + "' is a decorator and needs exactly one child");
    if (registered_control) fail(element, "'" + element.name + "' is a control node and needs at least one child");
  } else {
    if (schema && !registered_decorator && !registered_control) fail(element, "'" + element.name + "' is an action and cannot have a child");

    // 未登録の種別は子の数で決める
    if (registered_decorator || (!schema && element.children.size() == 1)) {
      if (element.children.size() != 1) fail(element, "<" + element.name + "> (a custom decorator) must have exactly one child");

      auto out = std::make_unique<ir::Decorator>();
      out->name = element.name;
      out->location = element.location;
      out->kind = Kind::CustomDecorator;
      out->type = element.name;
      out->ports = ports(element, schema);
      out->child = NodeAnalyzer(context_).analyze(element.children[0]);
      return out;
    }

    auto out = std::make_unique<ir::Control>();
    out->name = element.name;
    out->location = element.location;
    out->kind = Kind::CustomControl;
    out->type = element.name;
    out->ports = ports(element, schema);
    for (auto& child : element.children) out->children.push_back(NodeAnalyzer(context_).analyze(child));
    return out;
  }

  auto out = std::make_unique<ir::Action>();
  out->name = element.name;
  out->location = element.location;
  out->type = element.name;
  out->ports = ports(element, schema);
  return out;
}

ir::Ports RegisteredNodeAnalyzer::ports(const Element& element, const NodeSchema* schema) {
  KeyUsage& usage = context_.usage;
  ir::Ports out;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (is_key(attribute_value) && is_root_key(strip_braces(attribute_value))) fail(element, at_message);

    ir::Argument argument = argument_of(attribute_value);

    if (!schema) {
      if (argument.form == ir::Argument::Form::Key) usage.key_uses.push_back({argument.text, nullptr, element.location});
    } else {
      const NodeSchema::Port* port = schema->port(attribute_name);
      if (!port) fail(element, "<" + element.name + "> has no port '" + attribute_name + "'");

      const std::string description = "port '" + attribute_name + "' of <" + element.name + ">";

      if (argument.form == ir::Argument::Form::Key) {
        usage.key_uses.push_back({argument.text, port->type, element.location});
        if (port->output) usage.written.insert(argument.text);
      } else if (port->output) {
        fail(element, description + " is an output and needs a {key}");
      } else if (!port->type->parse) {
        fail(element, description + " is " + type_name(*port->type) + ", which cannot be written as a literal");
      } else if (!context_.global.literals.readable(*port->type, argument.text)) {
        fail(element, description + ": cannot read '" + argument.text + "' as " + type_name(*port->type));
      }
    }

    out.emplace_back(attribute_name, std::move(argument));
  }

  if (schema) {
    for (auto& port : schema->ports) {
      if (port.has_default || element.get_attribute_value(port.name)) continue;
      fail(element, "<" + element.name + "> requires port '" + port.name + "'");
    }

    // ReadonlyUse / Use は、属性に {key} と書いたポートと同じに扱う。SubTree に埋め込むときもほかのポートと同じく付け替わる
    for (auto& use : schema->uses) {
      usage.key_uses.push_back({use.key, use.type, element.location});
      if (use.output) usage.written.insert(use.key);
      out.emplace_back(use_port_name(use.key), ir::Argument{ir::Argument::Form::Key, use.key});
    }
  }

  return out;
}

}  // namespace kodama::builder
