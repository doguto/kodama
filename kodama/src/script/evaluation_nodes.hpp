#pragma once
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "script/evaluation.hpp"

// compiler.cpp だけが使う、評価の木のノード
namespace kodama::script::evaluation {

template <class T>
struct ReadInteger final : IntegerExpression {
  const Slot<T>* slot;
  explicit ReadInteger(const Slot<T>* slot) : slot(slot) {}
  int64_t evaluate() const override { return slot->value; }
};

template <class T>
struct ReadFloat final : FloatExpression {
  const Slot<T>* slot;
  explicit ReadFloat(const Slot<T>* slot) : slot(slot) {}
  double evaluate() const override { return slot->value; }
};

struct ReadBoolean final : BooleanExpression {
  const Slot<bool>* slot;
  explicit ReadBoolean(const Slot<bool>* slot) : slot(slot) {}
  bool evaluate() const override { return slot->value; }
};

struct ReadString final : StringExpression {
  const Slot<std::string>* slot;
  explicit ReadString(const Slot<std::string>* slot) : slot(slot) {}
  const std::string& evaluate() const override { return slot->value; }
};

struct ConstantInteger final : IntegerExpression {
  int64_t value;
  explicit ConstantInteger(int64_t value) : value(value) {}
  int64_t evaluate() const override { return value; }
};

struct ConstantFloat final : FloatExpression {
  double value;
  explicit ConstantFloat(double value) : value(value) {}
  double evaluate() const override { return value; }
};

struct ConstantBoolean final : BooleanExpression {
  bool value;
  explicit ConstantBoolean(bool value) : value(value) {}
  bool evaluate() const override { return value; }
};

struct ConstantString final : StringExpression {
  std::string value;
  explicit ConstantString(std::string value) : value(std::move(value)) {}
  const std::string& evaluate() const override { return value; }
};

struct IntegerToFloat final : FloatExpression {
  std::unique_ptr<IntegerExpression> operand;
  explicit IntegerToFloat(std::unique_ptr<IntegerExpression> operand) : operand(std::move(operand)) {}
  double evaluate() const override { return static_cast<double>(operand->evaluate()); }
};

// 整数の演算は fold と同じく 2 の補数で桁あふれさせ、0 除算は 0 にする
struct WrappingPlus {
  int64_t operator()(int64_t left, int64_t right) const { return static_cast<int64_t>(static_cast<uint64_t>(left) + static_cast<uint64_t>(right)); }
};

struct WrappingMinus {
  int64_t operator()(int64_t left, int64_t right) const { return static_cast<int64_t>(static_cast<uint64_t>(left) - static_cast<uint64_t>(right)); }
};

struct WrappingMultiplies {
  int64_t operator()(int64_t left, int64_t right) const { return static_cast<int64_t>(static_cast<uint64_t>(left) * static_cast<uint64_t>(right)); }
};

// 最小値 / -1 はハードウェア例外になるので -1 を分ける
struct SafeDivides {
  int64_t operator()(int64_t left, int64_t right) const {
    if (right == 0) return 0;
    if (right == -1) return static_cast<int64_t>(0 - static_cast<uint64_t>(left));
    return left / right;
  }
};

struct SafeModulus {
  int64_t operator()(int64_t left, int64_t right) const { return right == 0 || right == -1 ? 0 : left % right; }
};

struct WrappingNegate {
  int64_t operator()(int64_t operand) const { return static_cast<int64_t>(0 - static_cast<uint64_t>(operand)); }
};

template <class Base, class Value, class Function>
struct Unary final : Base {
  std::unique_ptr<Base> operand;
  explicit Unary(std::unique_ptr<Base> operand) : operand(std::move(operand)) {}
  Value evaluate() const override { return Function{}(operand->evaluate()); }
};

template <class Base, class Value, class Function>
struct Arithmetic final : Base {
  std::unique_ptr<Base> left, right;
  Arithmetic(std::unique_ptr<Base> left, std::unique_ptr<Base> right) : left(std::move(left)), right(std::move(right)) {}
  Value evaluate() const override { return Function{}(left->evaluate(), right->evaluate()); }
};

template <class Base, class Function>
struct Comparison final : BooleanExpression {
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
struct SlotSlotComparison final : BooleanExpression {
  const Slot<Left>* left;
  const Slot<Right>* right;
  SlotSlotComparison(const Slot<Left>* left, const Slot<Right>* right) : left(left), right(right) {}
  bool evaluate() const override { return Function{}(as_common<Common>(left->value), as_common<Common>(right->value)); }
};

template <class Common, class Left, class Function>
struct SlotConstantComparison final : BooleanExpression {
  const Slot<Left>* left;
  Common right;
  SlotConstantComparison(const Slot<Left>* left, Common right) : left(left), right(std::move(right)) {}
  bool evaluate() const override { return Function{}(as_common<Common>(left->value), right); }
};

struct LogicalNot final : BooleanExpression {
  std::unique_ptr<BooleanExpression> operand;
  explicit LogicalNot(std::unique_ptr<BooleanExpression> operand) : operand(std::move(operand)) {}
  bool evaluate() const override { return !operand->evaluate(); }
};

// a && b && c ... を1つのノードにし、左から順に短絡評価する。2項ずつの入れ子にすると、項ごとに仮想呼び出しが1段増える
struct LogicalAnd final : BooleanExpression {
  std::vector<std::unique_ptr<BooleanExpression>> operands;
  explicit LogicalAnd(std::vector<std::unique_ptr<BooleanExpression>> operands) : operands(std::move(operands)) {}
  bool evaluate() const override {
    for (const auto& operand : operands) {
      if (!operand->evaluate()) return false;
    }
    return true;
  }
};

struct LogicalOr final : BooleanExpression {
  std::vector<std::unique_ptr<BooleanExpression>> operands;
  explicit LogicalOr(std::vector<std::unique_ptr<BooleanExpression>> operands) : operands(std::move(operands)) {}
  bool evaluate() const override {
    for (const auto& operand : operands) {
      if (operand->evaluate()) return true;
    }
    return false;
  }
};

template <class Base, class Value>
struct Conditional final : Base {
  std::unique_ptr<BooleanExpression> condition;
  std::unique_ptr<Base> when_true, when_false;
  Conditional(std::unique_ptr<BooleanExpression> condition, std::unique_ptr<Base> when_true, std::unique_ptr<Base> when_false)
      : condition(std::move(condition)), when_true(std::move(when_true)), when_false(std::move(when_false)) {}
  Value evaluate() const override { return condition->evaluate() ? when_true->evaluate() : when_false->evaluate(); }
};

// 値が変わったときだけ版を上げる
template <class T, class V>
void store(Slot<T>& slot, const V& value) {
  T new_value = static_cast<T>(value);
  if (slot.value != new_value) {
    slot.value = std::move(new_value);
    slot.bump();
  }
}

template <class T, class Source>
struct Set final : Assignment {
  Slot<T>* slot;
  std::unique_ptr<Source> value;
  Set(Slot<T>* slot, std::unique_ptr<Source> value) : slot(slot), value(std::move(value)) {}
  void execute() const override { store(*slot, value->evaluate()); }
};

// x += v など。int は int64_t、float は double で計算する
template <class T, class Source, class Value, class Function>
struct Update final : Assignment {
  Slot<T>* slot;
  std::unique_ptr<Source> value;
  Update(Slot<T>* slot, std::unique_ptr<Source> value) : slot(slot), value(std::move(value)) {}
  void execute() const override { store(*slot, Function{}(static_cast<Value>(slot->value), value->evaluate())); }
};

}  // namespace kodama::script::evaluation
