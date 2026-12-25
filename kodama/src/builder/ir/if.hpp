#pragma once
#include <memory>
#include <string>
#include <utility>

#include "builder/ir/single_child_node.hpp"
#include "kodama/core/status.hpp"
#include "script/ast/expression.hpp"

namespace kodama::builder::ir {

// 子に入るときだけ条件を評価する
class If final : public SingleChildNode {
 public:
  If(std::string name, const Location& location, script::ExpressionPointer condition, Status otherwise, std::unique_ptr<Node> child)
      : SingleChildNode(std::move(name), location, std::move(child)),
        condition(std::move(condition)),
        otherwise(otherwise) {}

  void accept(Visitor& visitor) const override;

  script::ExpressionPointer condition;

  // 条件が偽のときの Status
  Status otherwise;
};

}  // namespace kodama::builder::ir
