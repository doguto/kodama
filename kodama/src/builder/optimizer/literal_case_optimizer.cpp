#include "builder/optimizer/literal_case_optimizer.hpp"

#include "builder/ir/switch.hpp"
#include "core/as.hpp"
#include "script/ast/boolean_literal.hpp"

namespace kodama::builder {

bool LiteralCaseOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* switch_node = as<ir::Switch>(*node);
  if (!switch_node) return false;

  auto& cases = switch_node->cases;
  auto& children = switch_node->children;
  bool changed = false;

  for (size_t index = 0; index < cases.size();) {
    auto* literal = as<script::BooleanLiteral>(*cases[index]);
    if (!literal) {
      index++;
      continue;
    }

    changed = true;

    // 選ばれない case
    if (!literal->value) {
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

  return changed;
}

}  // namespace kodama::builder
