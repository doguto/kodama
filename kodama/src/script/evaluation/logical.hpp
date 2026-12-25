#pragma once
#include <memory>
#include <utility>
#include <vector>

#include "script/evaluation/evaluator.hpp"

namespace kodama::script::evaluation {

struct LogicalNot final : BooleanEvaluator {
  std::unique_ptr<BooleanEvaluator> operand;
  explicit LogicalNot(std::unique_ptr<BooleanEvaluator> operand) : operand(std::move(operand)) {}
  bool evaluate() const override { return !operand->evaluate(); }
};

// a && b && c ... を1つのノードにし、左から順に短絡評価する。2項ずつの入れ子にすると、項ごとに仮想呼び出しが1段増える
struct LogicalAnd final : BooleanEvaluator {
  std::vector<std::unique_ptr<BooleanEvaluator>> operands;
  explicit LogicalAnd(std::vector<std::unique_ptr<BooleanEvaluator>> operands) : operands(std::move(operands)) {}
  bool evaluate() const override {
    for (const auto& operand : operands) {
      if (!operand->evaluate()) return false;
    }
    return true;
  }
};

struct LogicalOr final : BooleanEvaluator {
  std::vector<std::unique_ptr<BooleanEvaluator>> operands;
  explicit LogicalOr(std::vector<std::unique_ptr<BooleanEvaluator>> operands) : operands(std::move(operands)) {}
  bool evaluate() const override {
    for (const auto& operand : operands) {
      if (operand->evaluate()) return true;
    }
    return false;
  }
};

}  // namespace kodama::script::evaluation
