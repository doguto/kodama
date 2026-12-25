#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/multiple_children_node.hpp"
#include "script/ast/expression.hpp"

namespace kodama::builder::ir {

// case ごとの条件を、子に入るときだけ前から順に評価する。children は case ごと + default
class Switch final : public MultipleChildrenNode {
 public:
  Switch(
    std::string name,
    const Location& location,
    std::vector<script::ExpressionPointer> cases,
    std::vector<std::unique_ptr<Node>> children
  )
      : MultipleChildrenNode(std::move(name), location, std::move(children)), cases(std::move(cases)) {}

  void accept(Visitor& visitor) const override;

  std::vector<script::ExpressionPointer> cases;
};

}  // namespace kodama::builder::ir
