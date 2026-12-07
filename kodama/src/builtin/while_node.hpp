#pragma once
#include <cstdint>
#include <memory>

#include "kodama/detail/runtime/node.hpp"
#include "script/compiler.hpp"

namespace kodama::builtin {

// 子が Running の間も毎 tick 条件を評価し、偽になったら子を halt して otherwise を返す
class WhileNode final : public Node {
 public:
  WhileNode(std::unique_ptr<script::BooleanExpression> condition, uint32_t child, Status otherwise);

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t child_;
  Status otherwise_;
  bool active_ = false;
};

}  // namespace kodama::builtin
