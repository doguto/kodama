#pragma once
#include <memory>
#include <utility>

#include "script/evaluation/evaluator.hpp"

namespace kodama::script::evaluation {

template <class Base, class Value>
struct Select final : Base {
  std::unique_ptr<BooleanEvaluator> condition;
  std::unique_ptr<Base> when_true, when_false;
  Select(std::unique_ptr<BooleanEvaluator> condition, std::unique_ptr<Base> when_true, std::unique_ptr<Base> when_false)
      : condition(std::move(condition)), when_true(std::move(when_true)), when_false(std::move(when_false)) {}
  Value evaluate() const override { return condition->evaluate() ? when_true->evaluate() : when_false->evaluate(); }
};

}  // namespace kodama::script::evaluation
