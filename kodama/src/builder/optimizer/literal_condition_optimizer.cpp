#include "builder/optimizer/literal_condition_optimizer.hpp"

#include "builder/helper/expression_helper.hpp"
#include "builder/helper/replace_node_helper.hpp"

namespace kodama::builder {

bool LiteralConditionOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* decorator = ir::as<ir::Decorator>(*node);
  if (!decorator || (decorator->kind != Kind::If && decorator->kind != Kind::While)) return false;

  const bool* value = literal_boolean(*decorator->condition);
  if (!value) return false;

  if (!*value) {
    node = replace_with_constant_node(static_cast<Status>(decorator->second_parameter), *decorator);
    return true;
  }

  if (decorator->kind == Kind::If || decorator->parameter == 1) {
    node = std::move(decorator->child);
    return true;
  }

  decorator->kind = Kind::Repeat;
  decorator->condition = nullptr;
  decorator->second_parameter = 0;
  return true;
}

}  // namespace kodama::builder
