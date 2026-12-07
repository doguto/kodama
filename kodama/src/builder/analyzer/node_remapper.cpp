#include "builder/analyzer/node_remapper.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/key_type.hpp"
#include "builder/analyzer/script_literal.hpp"
#include "builder/helper/key_notation_helper.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> NodeRemapper::remap(const ir::Node& node) const {
  if (auto* action = dynamic_cast<const ir::Action*>(&node)) {
    auto out = std::make_unique<ir::Action>();
    copy_base(node, *out);
    out->type = action->type;
    out->ports = copy_ports(action->ports);
    return out;
  }

  if (auto* script = dynamic_cast<const ir::Script*>(&node)) {
    auto out = std::make_unique<ir::Script>();
    copy_base(node, *out);
    out->statements = copy_statements(script->statements);
    return out;
  }

  if (auto* decorator = dynamic_cast<const ir::Decorator*>(&node)) {
    auto out = std::make_unique<ir::Decorator>();
    copy_base(node, *out);
    out->kind = decorator->kind;
    out->parameter = decorator->parameter;
    out->second_parameter = decorator->second_parameter;
    if (decorator->condition) out->condition = copy_condition(*decorator->condition);
    out->type = decorator->type;
    out->ports = copy_ports(decorator->ports);
    out->child = remap(*decorator->child);
    return out;
  }

  auto& control = dynamic_cast<const ir::Control&>(node);
  auto out = std::make_unique<ir::Control>();
  copy_base(node, *out);
  out->kind = control.kind;
  out->parameter = control.parameter;
  out->second_parameter = control.second_parameter;
  for (auto& condition : control.cases) out->cases.push_back(copy_condition(*condition));
  out->type = control.type;
  out->ports = copy_ports(control.ports);
  for (auto& child : control.children) out->children.push_back(remap(*child));
  return out;
}

void NodeRemapper::copy_base(const ir::Node& from, ir::Node& to) const {
  to.name = name_prefix_ + from.name;
  to.location = from.location;
}

ir::Ports NodeRemapper::copy_ports(const ir::Ports& ports) const {
  ir::Ports out;
  for (auto& [name, argument] : ports) {
    if (argument.form == ir::Argument::Form::Key) out.emplace_back(name, argument_of(resolve_(argument.text)));
    else out.emplace_back(name, argument);
  }
  return out;
}

std::unique_ptr<script::Expression> NodeRemapper::copy_condition(const script::Expression& condition) const {
  auto out = std::make_unique<script::Expression>(condition);
  rename(*out);
  return out;
}

std::vector<script::Statement> NodeRemapper::copy_statements(const std::vector<script::Statement>& statements) const {
  std::vector<script::Statement> out = statements;

  for (auto& statement : out) {
    rename(statement.value);

    std::string resolved = resolve_(statement.variable);
    if (!is_key(resolved)) {
      fail(statement.location, "cannot assign to '" + statement.variable + "': the SubTree argument is the literal '" + resolved + "'");
    }
    statement.variable = strip_braces(resolved);
  }

  return out;
}

void NodeRemapper::rename(script::Expression& expression) const {
  for (auto& child : expression.children) rename(child);

  // Condition の呼び出しの引数は、ポートと同じく付け替える
  for (auto& argument : expression.arguments) {
    if (!argument.is_key) continue;

    std::string resolved = resolve_(argument.text);
    argument.is_key = is_key(resolved);
    argument.text = argument.is_key ? strip_braces(resolved) : resolved;
  }

  if (expression.operation != script::Operation::Variable) return;

  std::string resolved = resolve_(expression.text);
  if (is_key(resolved)) {
    expression.text = strip_braces(resolved);
    return;
  }

  script::Type type = script::Type::Unknown;
  if (signature_) {
    auto found = signature_->keys.find(expression.text);
    if (found != signature_->keys.end() && found->second.type) type = script_type_of(*found->second.type);
  }

  make_literal(expression, resolved, type);
}

}  // namespace kodama::builder
