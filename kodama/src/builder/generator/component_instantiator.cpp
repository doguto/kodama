#include "builder/generator/component_instantiator.hpp"

#include <utility>

#include "builder/analyzer/key_notation.hpp"
#include "component/port_declaration_scope.hpp"
#include "kodama/component/condition.hpp"

namespace kodama::builder {

namespace {

struct ConditionCall final : script::BooleanEvaluator {
  std::unique_ptr<Condition, ComponentDestroyer> condition;

  explicit ConditionCall(std::unique_ptr<Condition, ComponentDestroyer> condition) : condition(std::move(condition)) {}

  bool evaluate() const override { return condition->evaluate(); }
};

}  // namespace

std::unique_ptr<Component, ComponentDestroyer> ComponentInstantiator::instantiate(
  const std::string& type, const ir::Ports& ports, const std::string& error_prefix
) const {
  const ComponentSchema* schema = registry_.find(type);
  if (!schema) throw Error(error_prefix + "unknown node type '" + type + "'");

  void* memory = memory_.allocate(schema->factory.size, schema->factory.alignment);
  std::vector<PortDeclaration> declarations;
  std::unique_ptr<Component, ComponentDestroyer> component;
  try {
    PortDeclarationScope scope(declarations);
    component.reset(schema->factory.construct(memory));
  } catch (const std::exception& error) {
    throw Error(error_prefix + error.what());
  }

  bind_ports(declarations, ports, error_prefix);
  component->context_ = &context_;
  return component;
}

std::unique_ptr<script::BooleanEvaluator> ComponentInstantiator::instantiate_condition(const script::Call& call) const {
  ir::Ports ports;
  for (auto& argument : call.arguments) {
    ports.emplace_back(argument.port, ir::Argument{argument.is_key ? ir::Argument::Form::Key : ir::Argument::Form::Literal, argument.text});
  }

  auto component = instantiate(call.condition, ports, to_string(call.location) + ": " + call.condition + ": ");
  return std::make_unique<ConditionCall>(
      std::unique_ptr<Condition, ComponentDestroyer>(static_cast<Condition*>(component.release())));
}

void ComponentInstantiator::bind_ports(
  const std::vector<PortDeclaration>& declarations, const ir::Ports& ports, const std::string& error_prefix
) const {
  for (auto& port : declarations) {
    const std::string name = port.fixed_key ? use_port_name(port.name) : port.name;
    const ir::Argument* argument = nullptr;
    for (auto& [port_name, given] : ports) {
      if (port_name == name) argument = &given;
    }

    SlotBase* slot;
    if (!argument) {
      if (!port.default_value.has_value()) throw Error(error_prefix + "missing port '" + port.name + "'");
      slot = blackboard_.anonymous(*port.type);
      port.type->assign(*slot, port.default_value);
    } else if (argument->form == ir::Argument::Form::Key) {
      slot = blackboard_.slot(argument->text, *port.type);
    } else {
      slot = blackboard_.anonymous(*port.type);
      if (!port.type->parse || !port.type->parse(*slot, argument->text)) {
        throw Error(error_prefix + "port '" + port.name + "': cannot read '" + argument->text + "'");
      }
    }

    port.bind(port.port, slot);
  }
}

}  // namespace kodama::builder
