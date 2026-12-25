#pragma once
#include <cstdint>
#include <memory>

#include "kodama/runtime/decorator.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::builtin {

class WhileNode final : public Decorator {
 public:
  WhileNode(std::unique_ptr<script::BooleanEvaluator> condition, int32_t loop_count, Status otherwise);

  NodeResult tick() override;
  Status check() override;
  NodeResult next(Status child_status) override;

 private:
  std::unique_ptr<script::BooleanEvaluator> condition_;
  int32_t loop_count_;
  Status otherwise_;
  int64_t count_ = 0;
};

}  // namespace kodama::builtin
