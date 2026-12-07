#include "builder/optimizer/branch_optimizer.hpp"

#include "builder/optimizer/replace_node_helper.hpp"
#include "builder/optimizer/script_fold_optimizer.hpp"

namespace kodama::builder {

namespace {

bool optimize_if(std::unique_ptr<ir::Node>& node, ir::Decorator& decorator) {
  const bool* value = literal_boolean(*decorator.condition);
  if (!value) return false;

  if (!*value) {
    node = replace_with_constant_node(static_cast<Status>(decorator.second_parameter), decorator);
    return true;
  }

  if (decorator.kind == Kind::If || decorator.parameter == 1) {
    node = std::move(decorator.child);
    return true;
  }

  decorator.kind = Kind::Repeat;
  decorator.condition = nullptr;
  decorator.second_parameter = 0;
  return true;
}

bool optimize_if_else(std::unique_ptr<ir::Node>& node, ir::Control& control) {
  const bool* value = literal_boolean(*control.cases.front());
  if (!value) return false;

  node = std::move(*value ? control.children.front() : control.children.back());
  return true;
}

bool optimize_switch(std::unique_ptr<ir::Node>& node, ir::Control& control) {
  auto& cases = control.cases;
  auto& children = control.children;
  bool changed = false;

  for (size_t index = 0; index < cases.size();) {
    const bool* value = literal_boolean(*cases[index]);
    if (!value) {
      index++;
      continue;
    }

    changed = true;

    // 選ばれない case
    if (!*value) {
      cases.erase(cases.begin() + (long)index);
      children.erase(children.begin() + (long)index);
      continue;
    }

    // ここまで来たら必ず選ばれるので、この子を default にする
    cases.resize(index);
    children.resize(index + 1);
    break;
  }

  if (cases.empty()) {
    node = std::move(children.back());
    return true;
  }

  control.parameter = (int32_t)cases.size();
  return changed;
}

}  // namespace

bool BranchOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* decorator = ir::as<ir::Decorator>(*node)) {
    if (decorator->kind != Kind::If && decorator->kind != Kind::While) return false;
    return optimize_if(node, *decorator);
  }

  if (auto* control = ir::as<ir::Control>(*node)) {
    if (control->kind == Kind::IfElse) return optimize_if_else(node, *control);
    if (control->kind == Kind::Switch) return optimize_switch(node, *control);
  }

  return false;
}

}  // namespace kodama::builder
