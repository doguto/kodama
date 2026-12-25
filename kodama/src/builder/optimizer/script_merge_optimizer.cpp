#include "builder/optimizer/script_merge_optimizer.hpp"

#include <iterator>
#include <vector>

#include "builder/ir/control.hpp"
#include "builder/ir/script.hpp"
#include "core/as.hpp"

namespace kodama::builder {

bool ScriptMergeOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* control = as<ir::Control>(*node);
  if (!control) return false;
  if (control->kind != ir::ControlKind::Sequence && control->kind != ir::ControlKind::SequenceWithMemory) return false;

  std::vector<std::unique_ptr<ir::Node>> merged;
  bool changed = false;

  for (auto& child : control->children) {
    auto* script = as<ir::Script>(*child);
    auto* previous = merged.empty() ? nullptr : as<ir::Script>(*merged.back());
    if (!script || !previous) {
      merged.push_back(std::move(child));
      continue;
    }

    previous->statements.insert(previous->statements.end(), std::make_move_iterator(script->statements.begin()),
                                std::make_move_iterator(script->statements.end()));
    changed = true;
  }

  control->children = std::move(merged);
  return changed;
}

}  // namespace kodama::builder
