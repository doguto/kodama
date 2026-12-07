#pragma once
#include <cstdint>
#include <memory>

#include "kodama/detail/runtime/node.hpp"
#include "script/compiler.hpp"

namespace kodama::builtin {

class WhileNode final : public Node {
 public:
  WhileNode(std::unique_ptr<script::BooleanExpression> condition, uint32_t child, int32_t loop_count, Status otherwise);

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t child_;
  int32_t loop_count_;
  Status otherwise_;
  int64_t count_ = 0;
  bool active_ = false;
};

}  // namespace kodama::builtin
