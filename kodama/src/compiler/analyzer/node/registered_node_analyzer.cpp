#include "compiler/analyzer/node/registered_node_analyzer.hpp"

#include "compiler/analyzer/node_analyzer.hpp"
#include "compiler/type_name.hpp"

namespace kodama::analyzer {

using xml::Element;

std::unique_ptr<ir::Node> RegisteredNodeAnalyzer::analyze(const Element& element, const Scope& scope, const std::string& path, const std::string& name) {
  const SourceFile& source = context_.source();

  const NodeSchema* schema = context_.file.catalog.find(element.name);
  if (!schema && context_.file.strict) source.fail(element, "unknown node type '" + element.name + "'");

  if (!element.children.empty()) {
    if (element.children.size() != 1) source.fail(element, "<" + element.name + "> (a custom decorator) must have exactly one child");
    if (schema && !schema->decorator) source.fail(element, "'" + element.name + "' is a leaf and cannot have a child");

    auto out = std::make_unique<ir::Decorator>();
    out->name = name;
    out->location = element.location;
    out->kind = Kind::CustomDecorator;
    out->type = element.name;
    out->ports = ports(element, schema, scope);
    out->child = NodeAnalyzer(context_).analyze(element.children[0], scope, path);
    return out;
  }

  if (schema && schema->decorator) source.fail(element, "'" + element.name + "' is a decorator and needs exactly one child");

  auto out = std::make_unique<ir::Action>();
  out->name = name;
  out->location = element.location;
  out->type = element.name;
  out->ports = ports(element, schema, scope);
  return out;
}

ir::Ports RegisteredNodeAnalyzer::ports(const Element& element, const NodeSchema* schema, const Scope& scope) {
  const SourceFile& source = context_.source();
  KeyUsage& usage = context_.usage;
  ir::Ports out;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "name") continue;
    if (is_key(attribute_value) && attribute_value[1] == '@') source.fail(element, at_message);

    ir::Argument argument = argument_of(scope.value(attribute_value));

    if (!schema) {
      if (argument.form == ir::Argument::Form::Key) usage.key_uses.push_back({argument.text, nullptr, element.location});
    } else {
      const NodeSchema::Port* port = schema->port(attribute_name);
      if (!port) source.fail(element, "<" + element.name + "> has no port '" + attribute_name + "'");

      const std::string description = "port '" + attribute_name + "' of <" + element.name + ">";

      if (argument.form == ir::Argument::Form::Key) {
        usage.key_uses.push_back({argument.text, port->type, element.location});
        if (port->output) usage.written.insert(argument.text);
      } else if (port->output) {
        source.fail(element, description + " is an output and needs a {key}");
      } else if (!port->type->parse) {
        source.fail(element, description + " is " + type_name(*port->type) + ", which cannot be written as a literal");
      } else if (!context_.file.literals.readable(*port->type, argument.text)) {
        source.fail(element, description + ": cannot read '" + argument.text + "' as " + type_name(*port->type));
      }
    }

    out.emplace_back(attribute_name, std::move(argument));
  }

  if (schema) {
    for (auto& port : schema->ports) {
      if (port.has_default || element.attribute(port.name)) continue;
      source.fail(element, "<" + element.name + "> requires port '" + port.name + "'");
    }
  }

  return out;
}

}  // namespace kodama::analyzer
