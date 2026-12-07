#pragma once
#include <memory>

#include "kodama/runtime/control.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

class IfElseNode final : public Control {
 public:
  // 子は真のときと偽のときの2つ
  explicit IfElseNode(std::unique_ptr<script::BooleanExpression> condition) : condition_(std::move(condition)) {}

  NodeResult tick() override;

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
};

}  // namespace kodama::builtin
