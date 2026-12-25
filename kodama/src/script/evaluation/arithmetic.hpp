#pragma once
#include <memory>
#include <utility>

#include "script/evaluation/evaluator.hpp"

namespace kodama::script::evaluation {

template <class Base, class Value, class Function>
struct Negation final : Base {
  std::unique_ptr<Base> operand;
  explicit Negation(std::unique_ptr<Base> operand) : operand(std::move(operand)) {}
  Value evaluate() const override { return Function{}(operand->evaluate()); }
};

template <class Base, class Value, class Function>
struct Arithmetic final : Base {
  std::unique_ptr<Base> left, right;
  Arithmetic(std::unique_ptr<Base> left, std::unique_ptr<Base> right) : left(std::move(left)), right(std::move(right)) {}
  Value evaluate() const override { return Function{}(left->evaluate(), right->evaluate()); }
};

struct IntegerToFloat final : FloatEvaluator {
  std::unique_ptr<IntegerEvaluator> operand;
  explicit IntegerToFloat(std::unique_ptr<IntegerEvaluator> operand) : operand(std::move(operand)) {}
  double evaluate() const override { return static_cast<double>(operand->evaluate()); }
};

}  // namespace kodama::script::evaluation
