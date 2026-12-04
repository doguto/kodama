#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

bool FoldDecoratorIntoCondition::apply(std::unique_ptr<ir::Node>& node) {
  auto* decorator = as<ir::Decorator>(*node);
  if (!decorator || !is_status_mapping(decorator->kind)) return false;

  const ir::Script* condition = as_condition(*decorator->child);
  if (!condition) return false;

  if (decorator->kind == Kind::ForceSuccess || decorator->kind == Kind::ForceFailure) {
    node = make_constant(decorator->kind == Kind::ForceSuccess ? Status::Success : Status::Failure, *node);
    return true;
  }

  // Inverter
  script::Expression negation;
  negation.operation = script::Operation::Not;
  negation.location = condition->code->condition.location;
  negation.children.push_back(condition->code->condition);

  node = make_condition(std::move(negation), *condition);
  return true;
}

}  // namespace kodama::rules
