#pragma once
#include <memory>

#include "kodama/runtime/control.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::builtin {

class IfElseNode final : public Control {
 public:
  // 子は真のときと偽のときの2つ
  explicit IfElseNode(std::unique_ptr<script::BooleanEvaluator> condition) : condition_(std::move(condition)) {}

  NodeResult tick() override;

 private:
  std::unique_ptr<script::BooleanEvaluator> condition_;
};

}  // namespace kodama::builtin
