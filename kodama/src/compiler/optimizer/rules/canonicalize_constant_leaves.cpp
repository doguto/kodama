#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

bool CanonicalizeConstantLeaves::apply(std::unique_ptr<ir::Node>& node) {
  const auto* action = as<ir::Action>(*node);
  if (!action) return false;

  const NodeSchema* schema = catalog_.find(action->type);
  if (!schema || !schema->constant) return false;

  node = make_constant(*schema->constant, *node);
  return true;
}

}  // namespace kodama::rules
