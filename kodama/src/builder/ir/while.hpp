#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "builder/ir/single_child_node.hpp"
#include "kodama/core/status.hpp"
#include "script/ast/expression.hpp"

namespace kodama::builder::ir {

// 子が Running の間も毎 tick 条件を評価し、偽になったら子を halt する
class While final : public SingleChildNode {
 public:
  While(
    std::string name,
    const Location& location,
    script::ExpressionPointer condition,
    Status otherwise,
    int32_t loop_count,
    std::unique_ptr<Node> child
  )
      : SingleChildNode(std::move(name), location, std::move(child)),
        condition(std::move(condition)),
        otherwise(otherwise),
        loop_count(loop_count) {}

  void accept(Visitor& visitor) const override;

  script::ExpressionPointer condition;

  // 条件が偽のときの Status
  Status otherwise;

  // -1 で無限
  int32_t loop_count;
};

}  // namespace kodama::builder::ir
