#pragma once
#include <memory>
#include <type_traits>
#include <utility>

#include "kodama/blackboard/slot.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::script::evaluation {

template <class Base, class Function>
struct Comparison final : BooleanEvaluator {
  std::unique_ptr<Base> left, right;
  Comparison(std::unique_ptr<Base> left, std::unique_ptr<Base> right) : left(std::move(left)), right(std::move(right)) {}
  bool evaluate() const override { return Function{}(left->evaluate(), right->evaluate()); }
};

template <class Common, class T>
decltype(auto) as_common(const T& value) {
  if constexpr (std::is_same_v<Common, T>) return (value);
  else return static_cast<Common>(value);
}

// 条件のほとんどは「変数 比較 変数」「変数 比較 定数」なので、葉ごと 1 つのノードにして呼び出しを減らす
template <class Common, class Left, class Right, class Function>
struct SlotSlotComparison final : BooleanEvaluator {
  const Slot<Left>* left;
  const Slot<Right>* right;
  SlotSlotComparison(const Slot<Left>* left, const Slot<Right>* right) : left(left), right(right) {}
  bool evaluate() const override { return Function{}(as_common<Common>(left->value), as_common<Common>(right->value)); }
};

template <class Common, class Left, class Function>
struct SlotConstantComparison final : BooleanEvaluator {
  const Slot<Left>* left;
  Common right;
  SlotConstantComparison(const Slot<Left>* left, Common right) : left(left), right(std::move(right)) {}
  bool evaluate() const override { return Function{}(as_common<Common>(left->value), right); }
};

}  // namespace kodama::script::evaluation
