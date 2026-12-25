#pragma once
#include <memory>
#include <vector>

#include "kodama/runtime/control.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::builtin {

class SwitchNode final : public Control {
 public:
  // 子は case ごと + default
  explicit SwitchNode(std::vector<std::unique_ptr<script::BooleanEvaluator>> cases) : cases_(std::move(cases)) {}

  NodeResult tick() override;

 private:
  std::vector<std::unique_ptr<script::BooleanEvaluator>> cases_;
};

}  // namespace kodama::builtin
