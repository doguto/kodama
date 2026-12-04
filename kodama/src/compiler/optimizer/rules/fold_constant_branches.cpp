#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"
#include "script/fold.hpp"

namespace kodama::rules {

namespace {

bool fold_precondition(std::unique_ptr<ir::Node>& node, ir::Decorator& precondition) {
  const bool* value = script::literal_boolean(precondition.condition->condition);
  if (!value) return false;

  if (*value) node = std::move(precondition.child);
  else node = make_constant(static_cast<Status>(precondition.second_parameter), precondition);

  return true;
}

// case は前から順に評価され、最初に真になった case の子を選ぶ
bool fold_switch(std::unique_ptr<ir::Node>& node, ir::Control& control) {
  bool changed = false;

  for (size_t index = 0; index < control.cases.size();) {
    const bool* value = script::literal_boolean(control.cases[index]->condition);

    if (!value) {
      index++;
      continue;
    }

    changed = true;

    // 選ばれない case
    if (!*value) {
      control.cases.erase(control.cases.begin() + (long)index);
      control.children.erase(control.children.begin() + (long)index);
      continue;
    }

    // ここまで来たら必ず選ばれるので、この子を default にする
    control.cases.resize(index);
    control.children.resize(index + 1);
    break;
  }

  control.parameter = (int32_t)control.cases.size();
  if (control.cases.empty()) node = std::move(control.children.back());

  return changed;
}

}  // namespace

bool FoldConstantBranches::apply(std::unique_ptr<ir::Node>& node) {
  if (auto* decorator = as<ir::Decorator>(*node)) {
    if (decorator->kind == Kind::Precondition) return fold_precondition(node, *decorator);

    if (decorator->kind == Kind::Timeout && decorator->parameter <= 0) {
      node = make_constant(Status::Failure, *node);
      return true;
    }
  }

  if (auto* control = as<ir::Control>(*node); control && control->kind == Kind::Switch) return fold_switch(node, *control);

  return false;
}

}  // namespace kodama::rules
