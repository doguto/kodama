#include "builder/optimizer/literal_case_optimizer.hpp"

#include "builder/helper/expression_helper.hpp"

namespace kodama::builder {

bool LiteralCaseOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* control = ir::as<ir::Control>(*node);
  if (!control || control->kind != Kind::Switch) return false;

  auto& cases = control->cases;
  auto& children = control->children;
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

  control->parameter = (int32_t)cases.size();
  return changed;
}

}  // namespace kodama::builder
