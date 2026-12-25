#include "builder/optimizer/literal_condition_optimizer.hpp"

#include "builder/ir/constant.hpp"
#include "builder/ir/if.hpp"
#include "builder/ir/if_else.hpp"
#include "builder/ir/repeat.hpp"
#include "builder/ir/while.hpp"
#include "core/as.hpp"
#include "script/ast/boolean_literal.hpp"

namespace kodama::builder {

bool LiteralConditionOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* if_node = as<ir::If>(*node)) {
    auto* literal = as<script::BooleanLiteral>(*if_node->condition);
    if (!literal) return false;

    if (literal->value) node = std::move(if_node->child);
    else node = std::make_unique<ir::Constant>(if_node->name, if_node->location, if_node->otherwise);
    return true;
  }

  if (auto* while_node = as<ir::While>(*node)) {
    auto* literal = as<script::BooleanLiteral>(*while_node->condition);
    if (!literal) return false;

    if (!literal->value) node = std::make_unique<ir::Constant>(while_node->name, while_node->location, while_node->otherwise);
    else if (while_node->loop_count == 1) node = std::move(while_node->child);
    else node = std::make_unique<ir::Repeat>(while_node->name, while_node->location, while_node->loop_count, std::move(while_node->child));
    return true;
  }

  if (auto* if_else = as<ir::IfElse>(*node)) {
    auto* literal = as<script::BooleanLiteral>(*if_else->condition);
    if (!literal) return false;

    node = std::move(literal->value ? if_else->children.front() : if_else->children.back());
    return true;
  }

  return false;
}

}  // namespace kodama::builder
