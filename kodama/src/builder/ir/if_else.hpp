#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "builder/ir/multiple_children_node.hpp"
#include "script/ast/expression.hpp"

namespace kodama::builder::ir {

// 条件を子に入るときだけ評価する。children は真のとき + 偽のとき
class IfElse final : public MultipleChildrenNode {
 public:
  IfElse(std::string name, const Location& location, script::ExpressionPointer condition, std::vector<std::unique_ptr<Node>> children)
      : MultipleChildrenNode(std::move(name), location, std::move(children)), condition(std::move(condition)) {}

  void accept(Visitor& visitor) const override;

  script::ExpressionPointer condition;
};

}  // namespace kodama::builder::ir
