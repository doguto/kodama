#pragma once
#include <memory>

#include "kodama/runtime/decorator.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::builtin {

class IfNode final : public Decorator {
 public:
  IfNode(std::unique_ptr<script::BooleanEvaluator> condition, const Status otherwise)
      : condition_(std::move(condition)), otherwise_(otherwise) {}

  NodeResult tick() override;

 private:
  std::unique_ptr<script::BooleanEvaluator> condition_;
  Status otherwise_;
};

}  // namespace kodama::builtin
