#pragma once
#include <cstdint>
#include <memory>

#include "kodama/detail/runtime/checkpoint_node.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

class WhileNode final : public CheckpointNode {
 public:
  WhileNode(std::unique_ptr<script::BooleanExpression> condition, uint32_t child, int32_t loop_count, Status otherwise);

  NodeResult tick(Context&) override;
  Status check(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t child_;
  int32_t loop_count_;
  Status otherwise_;
  int64_t count_ = 0;
};

}  // namespace kodama::builtin
