#include "compiler/optimizer/node/switch_optimizer.hpp"

#include "compiler/optimizer/condition_helper.hpp"
#include "compiler/optimizer/node_optimizer.hpp"
#include "script/fold.hpp"

namespace kodama::optimizer {

std::unique_ptr<ir::Node> SwitchOptimizer::rebuild(std::unique_ptr<ir::Control> node) const {
  for (auto& child : node->children) child = NodeOptimizer(catalog_).rebuild(std::move(child));

  auto& cases = node->cases;
  auto& children = node->children;

  for (size_t index = 0; index < cases.size();) {
    fold_constants(cases[index]);

    const bool* value = script::literal_boolean(cases[index]->condition);
    if (!value) {
      index++;
      continue;
    }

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

  if (cases.empty()) return std::move(children.back());

  node->parameter = (int32_t)cases.size();
  return node;
}

}  // namespace kodama::optimizer
