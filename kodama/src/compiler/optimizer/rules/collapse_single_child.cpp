#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

namespace {

bool returns_only_child(const ir::Control& control) {
  if (control.children.size() != 1) return false;
  if (is_sequential(control.kind)) return true;

  if (is_parallel(control.kind)) {
    const ParallelThresholds thresholds = parallel_thresholds(control.kind, control.parameter, control.second_parameter, 1);
    return thresholds.success == 1 && thresholds.failure == 1;
  }

  return false;
}

}  // namespace

bool CollapseSingleChild::apply(std::unique_ptr<ir::Node>& node) {
  auto* control = as<ir::Control>(*node);
  if (!control || !returns_only_child(*control)) return false;

  node = std::move(control->children.front());
  return true;
}

}  // namespace kodama::rules
