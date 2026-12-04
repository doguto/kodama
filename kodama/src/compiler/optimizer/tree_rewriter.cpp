#include "compiler/optimizer/tree_rewriter.hpp"

namespace kodama {

void TreeRewriter::run(ir::Module& module) {
  auto entry = module.trees.find(module.entry);
  if (entry == module.trees.end()) return;

  rewrite(entry->second.root);
}

void TreeRewriter::rewrite(std::unique_ptr<ir::Node>& node) {
  if (auto* decorator = ir::as<ir::Decorator>(*node)) rewrite(decorator->child);
  if (auto* control = ir::as<ir::Control>(*node)) {
    for (auto& child : control->children) rewrite(child);
  }

  // 規則が node を置き換えると、別の規則が当てはまるようになることがある
  for (bool changed = true; changed;) {
    changed = false;
    for (auto& rule : rules_) changed |= rule->apply(node);
  }
}

}  // namespace kodama
