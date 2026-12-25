#include "builder/analyzer/node_remapper.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/key_notation.hpp"
#include "builder/analyzer/key_type.hpp"
#include "core/as.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/unary.hpp"
#include "script/parser/literal_reader.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> NodeRemapper::remap(const ir::Node& node) {
  node.accept(*this);
  return std::move(result_);
}

void NodeRemapper::visit(const ir::Action& node) {
  result_ = std::make_unique<ir::Action>(name_of(node), node.location, node.type, remap(node.ports));
}

void NodeRemapper::visit(const ir::Script& node) {
  result_ = std::make_unique<ir::Script>(name_of(node), node.location, remap(node.statements));
}

void NodeRemapper::visit(const ir::Constant& node) {
  result_ = std::make_unique<ir::Constant>(name_of(node), node.location, node.status);
}

void NodeRemapper::visit(const ir::Decorator& node) {
  result_ = std::make_unique<ir::Decorator>(name_of(node), node.location, node.kind, remap(*node.child));
}

void NodeRemapper::visit(const ir::Repeat& node) {
  result_ = std::make_unique<ir::Repeat>(name_of(node), node.location, node.limit, remap(*node.child));
}

void NodeRemapper::visit(const ir::Retry& node) {
  result_ = std::make_unique<ir::Retry>(name_of(node), node.location, node.limit, remap(*node.child));
}

void NodeRemapper::visit(const ir::Timeout& node) {
  result_ = std::make_unique<ir::Timeout>(name_of(node), node.location, node.milliseconds, remap(*node.child));
}

void NodeRemapper::visit(const ir::Delay& node) {
  result_ = std::make_unique<ir::Delay>(name_of(node), node.location, node.milliseconds, remap(*node.child));
}

void NodeRemapper::visit(const ir::If& node) {
  result_ = std::make_unique<ir::If>(name_of(node), node.location, remap(node.condition), node.otherwise, remap(*node.child));
}

void NodeRemapper::visit(const ir::While& node) {
  result_ = std::make_unique<ir::While>(
      name_of(node), node.location, remap(node.condition), node.otherwise, node.loop_count, remap(*node.child));
}

void NodeRemapper::visit(const ir::CustomDecorator& node) {
  result_ = std::make_unique<ir::CustomDecorator>(name_of(node), node.location, node.type, remap(node.ports), remap(*node.child));
}

void NodeRemapper::visit(const ir::Control& node) {
  result_ = std::make_unique<ir::Control>(name_of(node), node.location, node.kind, remap(node.children));
}

void NodeRemapper::visit(const ir::Parallel& node) {
  result_ = std::make_unique<ir::Parallel>(
      name_of(node), node.location, node.success_threshold, node.failure_threshold, remap(node.children));
}

void NodeRemapper::visit(const ir::ParallelAll& node) {
  result_ = std::make_unique<ir::ParallelAll>(name_of(node), node.location, node.failure_threshold, remap(node.children));
}

void NodeRemapper::visit(const ir::IfElse& node) {
  result_ = std::make_unique<ir::IfElse>(name_of(node), node.location, remap(node.condition), remap(node.children));
}

void NodeRemapper::visit(const ir::Switch& node) {
  std::vector<script::ExpressionPointer> cases;
  for (auto& condition : node.cases) cases.push_back(remap(condition));
  result_ = std::make_unique<ir::Switch>(name_of(node), node.location, std::move(cases), remap(node.children));
}

void NodeRemapper::visit(const ir::CustomControl& node) {
  result_ = std::make_unique<ir::CustomControl>(name_of(node), node.location, node.type, remap(node.ports), remap(node.children));
}

std::string NodeRemapper::name_of(const ir::Node& node) const { return name_prefix_ + node.name; }

std::vector<std::unique_ptr<ir::Node>> NodeRemapper::remap(const std::vector<std::unique_ptr<ir::Node>>& children) {
  std::vector<std::unique_ptr<ir::Node>> out;
  for (auto& child : children) out.push_back(remap(*child));
  return out;
}

ir::Ports NodeRemapper::remap(const ir::Ports& ports) const {
  ir::Ports out;
  for (auto& [name, argument] : ports) {
    if (argument.form == ir::Argument::Form::Key) out.emplace_back(name, argument_of(resolve_(argument.text)));
    else out.emplace_back(name, argument);
  }
  return out;
}

std::vector<script::Statement> NodeRemapper::remap(const std::vector<script::Statement>& statements) const {
  std::vector<script::Statement> out = statements;
  for (auto& statement : out) {
    statement.value = remap(statement.value);

    std::string resolved = resolve_(statement.variable);
    if (!is_key(resolved)) {
      fail(statement.location, "cannot assign to '" + statement.variable + "': the SubTree argument is the literal '" + resolved + "'");
    }

    statement.variable = strip_braces(resolved);
  }
  return out;
}

script::ExpressionPointer NodeRemapper::remap(const script::ExpressionPointer& expression) const {
  if (auto* variable = as<script::Variable>(*expression)) return remap_variable(*variable);
  if (auto* call = as<script::Call>(*expression)) return remap_call(*call);

  if (auto* unary = as<script::Unary>(*expression)) {
    return std::make_shared<script::Unary>(unary->location, unary->unary_operator, remap(unary->operand));
  }

  if (auto* binary = as<script::Binary>(*expression)) {
    return std::make_shared<script::Binary>(binary->location, binary->binary_operator, remap(binary->left), remap(binary->right));
  }

  if (auto* conditional = as<script::Conditional>(*expression)) {
    return std::make_shared<script::Conditional>(
        conditional->location, remap(conditional->condition), remap(conditional->when_true), remap(conditional->when_false));
  }

  return expression;
}

script::ExpressionPointer NodeRemapper::remap_variable(const script::Variable& variable) const {
  std::string resolved = resolve_(variable.key);
  if (is_key(resolved)) return std::make_shared<script::Variable>(variable.location, strip_braces(resolved));

  script::Type type = script::Type::Unknown;
  if (signature_) {
    auto found = signature_->keys.find(variable.key);
    if (found != signature_->keys.end() && found->second.type) type = script_type_of(*found->second.type);
  }

  return script::read_literal(variable.location, resolved, type);
}

// 引数は、ポートと同じく付け替える
script::ExpressionPointer NodeRemapper::remap_call(const script::Call& call) const {
  std::vector<script::CallArgument> arguments = call.arguments;
  for (auto& argument : arguments) {
    if (!argument.is_key) continue;

    std::string resolved = resolve_(argument.text);
    argument.is_key = is_key(resolved);
    argument.text = argument.is_key ? strip_braces(resolved) : resolved;
  }
  return std::make_shared<script::Call>(call.location, call.condition, std::move(arguments));
}

}  // namespace kodama::builder
