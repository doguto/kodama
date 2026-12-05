#include "script/compiler.hpp"

#include <cstdlib>
#include <functional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>

#include "script/slot_kind.hpp"

namespace kodama::script {

namespace {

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

struct LogicalAnd final : BooleanExpression {
  std::unique_ptr<BooleanExpression> left, right;
  LogicalAnd(std::unique_ptr<BooleanExpression> left, std::unique_ptr<BooleanExpression> right) : left(std::move(left)), right(std::move(right)) {}
  bool evaluate() const override { return left->evaluate() && right->evaluate(); }
};

struct LogicalOr final : BooleanExpression {
  std::unique_ptr<BooleanExpression> left, right;
  LogicalOr(std::unique_ptr<BooleanExpression> left, std::unique_ptr<BooleanExpression> right) : left(std::move(left)), right(std::move(right)) {}
  bool evaluate() const override { return left->evaluate() || right->evaluate(); }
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

class Compiler {
 public:
  Compiler(const Environment& environment, Blackboard& blackboard) : environment_(environment), blackboard_(blackboard) {}

  // 読んだスロット
  std::vector<SlotBase*> reads;

  std::unique_ptr<BooleanExpression> boolean(const Expression& node) {
    switch (node.operation) {
      case Operation::Literal: return std::make_unique<ConstantBoolean>(node.boolean);
      case Operation::Variable: return std::make_unique<ReadBoolean>(typed_slot<bool>(node));
      case Operation::Not: return std::make_unique<LogicalNot>(boolean(node.children[0]));
      case Operation::And: return std::make_unique<LogicalAnd>(boolean(node.children[0]), boolean(node.children[1]));
      case Operation::Or: return std::make_unique<LogicalOr>(boolean(node.children[0]), boolean(node.children[1]));
      case Operation::Less: return comparison<std::less<>>(node);
      case Operation::LessEqual: return comparison<std::less_equal<>>(node);
      case Operation::Greater: return comparison<std::greater<>>(node);
      case Operation::GreaterEqual: return comparison<std::greater_equal<>>(node);
      case Operation::Equal: return comparison<std::equal_to<>>(node);
      case Operation::NotEqual: return comparison<std::not_equal_to<>>(node);
      case Operation::Conditional:
        return std::make_unique<Conditional<BooleanExpression, bool>>(boolean(node.children[0]), boolean(node.children[1]),
                                                                      boolean(node.children[2]));
      default: throw std::logic_error("script: not a bool expression");
    }
  }

  std::unique_ptr<Assignment> assignment(const Statement& statement) {
    SlotBase* slot = blackboard_.find(statement.variable);

    switch (slot_kind(*slot)) {
      case SlotKind::Boolean:
        return std::make_unique<Set<bool, BooleanExpression>>(static_cast<Slot<bool>*>(slot), boolean(statement.value));
      case SlotKind::Integer32: return integer_assignment(static_cast<Slot<int32_t>*>(slot), statement);
      case SlotKind::Integer64: return integer_assignment(static_cast<Slot<int64_t>*>(slot), statement);
      case SlotKind::UnsignedInteger32: return integer_assignment(static_cast<Slot<uint32_t>*>(slot), statement);
      case SlotKind::Double: return float_assignment(static_cast<Slot<double>*>(slot), statement);
      case SlotKind::Float: return float_assignment(static_cast<Slot<float>*>(slot), statement);
      case SlotKind::String:
        return std::make_unique<Set<std::string, StringExpression>>(static_cast<Slot<std::string>*>(slot), string(statement.value));
      case SlotKind::None: break;
    }
    throw std::logic_error("script: cannot assign to '" + statement.variable + "'");
  }

 private:
  SlotBase* read(const Expression& node) {
    SlotBase* slot = blackboard_.find(node.text);

    bool seen = false;
    for (auto* known : reads) seen |= known == slot;
    if (!seen) reads.push_back(slot);

    return slot;
  }

  template <class T>
  Slot<T>* typed_slot(const Expression& node) {
    SlotBase* slot = read(node);
    if (*slot->type->type != typeid(T)) throw std::logic_error("script: '" + node.text + "' has an unexpected slot type");
    return static_cast<Slot<T>*>(slot);
  }

  std::unique_ptr<IntegerExpression> integer(const Expression& node) {
    switch (node.operation) {
      case Operation::Literal: return std::make_unique<ConstantInteger>(node.integer);
      case Operation::Variable: {
        SlotBase* slot = read(node);
        switch (slot_kind(*slot)) {
          case SlotKind::Integer32: return std::make_unique<ReadInteger<int32_t>>(static_cast<Slot<int32_t>*>(slot));
          case SlotKind::Integer64: return std::make_unique<ReadInteger<int64_t>>(static_cast<Slot<int64_t>*>(slot));
          case SlotKind::UnsignedInteger32: return std::make_unique<ReadInteger<uint32_t>>(static_cast<Slot<uint32_t>*>(slot));
          default: throw std::logic_error("script: '" + node.text + "' is not an int slot");
        }
      }
      case Operation::Negate:
        return std::make_unique<Unary<IntegerExpression, int64_t, WrappingNegate>>(integer(node.children[0]));
      case Operation::Add: return integer_arithmetic<WrappingPlus>(node);
      case Operation::Subtract: return integer_arithmetic<WrappingMinus>(node);
      case Operation::Multiply: return integer_arithmetic<WrappingMultiplies>(node);
      case Operation::Divide: return integer_arithmetic<SafeDivides>(node);
      case Operation::Modulo: return integer_arithmetic<SafeModulus>(node);
      case Operation::Conditional:
        return std::make_unique<Conditional<IntegerExpression, int64_t>>(boolean(node.children[0]), integer(node.children[1]),
                                                                         integer(node.children[2]));
      default: throw std::logic_error("script: not an int expression");
    }
  }

  template <class Function>
  std::unique_ptr<IntegerExpression> integer_arithmetic(const Expression& node) {
    return std::make_unique<Arithmetic<IntegerExpression, int64_t, Function>>(integer(node.children[0]), integer(node.children[1]));
  }

  // int の式は double にしてから使う
  std::unique_ptr<FloatExpression> floating(const Expression& node) {
    if (type_of(node, environment_) == Type::Integer) return std::make_unique<IntegerToFloat>(integer(node));

    switch (node.operation) {
      case Operation::Literal: return std::make_unique<ConstantFloat>(node.number);
      case Operation::Variable: {
        SlotBase* slot = read(node);
        switch (slot_kind(*slot)) {
          case SlotKind::Double: return std::make_unique<ReadFloat<double>>(static_cast<Slot<double>*>(slot));
          case SlotKind::Float: return std::make_unique<ReadFloat<float>>(static_cast<Slot<float>*>(slot));
          default: throw std::logic_error("script: '" + node.text + "' is not a float slot");
        }
      }
      case Operation::Negate:
        return std::make_unique<Unary<FloatExpression, double, std::negate<>>>(floating(node.children[0]));
      case Operation::Add: return float_arithmetic<std::plus<>>(node);
      case Operation::Subtract: return float_arithmetic<std::minus<>>(node);
      case Operation::Multiply: return float_arithmetic<std::multiplies<>>(node);
      case Operation::Divide: return float_arithmetic<std::divides<>>(node);
      case Operation::Conditional:
        return std::make_unique<Conditional<FloatExpression, double>>(boolean(node.children[0]), floating(node.children[1]),
                                                                      floating(node.children[2]));
      default: throw std::logic_error("script: not a float expression");
    }
  }

  template <class Function>
  std::unique_ptr<FloatExpression> float_arithmetic(const Expression& node) {
    return std::make_unique<Arithmetic<FloatExpression, double, Function>>(floating(node.children[0]), floating(node.children[1]));
  }

  std::unique_ptr<StringExpression> string(const Expression& node) {
    switch (node.operation) {
      case Operation::Literal: return std::make_unique<ConstantString>(node.text);
      case Operation::Variable: return std::make_unique<ReadString>(typed_slot<std::string>(node));
      case Operation::Conditional:
        return std::make_unique<Conditional<StringExpression, const std::string&>>(boolean(node.children[0]), string(node.children[1]),
                                                                                   string(node.children[2]));
      default: throw std::logic_error("script: not a string expression");
    }
  }

  template <class Function>
  std::unique_ptr<BooleanExpression> comparison(const Expression& node) {
    const Expression& left = node.children[0];
    const Type left_type = type_of(left, environment_);

    // Switch の case の値を比べる相手の型で読む（型は検査済み）
    Expression right = node.children[1];
    if (right.flexible) {
      right.flexible = false;
      right.literal_type = left_type;
      if (left_type == Type::Integer) right.integer = std::strtoll(right.text.c_str(), nullptr, 10);
      else if (left_type == Type::Float) right.number = std::strtod(right.text.c_str(), nullptr);
      else if (left_type == Type::Boolean) right.boolean = right.text == "true";
    }
    const Type right_type = type_of(right, environment_);

    const bool right_is_leaf = right.operation == Operation::Variable || right.operation == Operation::Literal;
    if (left.operation == Operation::Variable && right_is_leaf) {
      if (left_type == Type::String) {
        Slot<std::string>* left_slot = typed_slot<std::string>(left);
        if (right.operation == Operation::Literal) {
          return std::make_unique<SlotConstantComparison<std::string, std::string, Function>>(left_slot, right.text);
        }
        return std::make_unique<SlotSlotComparison<std::string, std::string, std::string, Function>>(left_slot,
                                                                                                    typed_slot<std::string>(right));
      }

      if (is_numeric(left_type) && is_numeric(right_type)) {
        if (left_type == Type::Float || right_type == Type::Float) return numeric_leaves<double, Function>(left, right);
        return numeric_leaves<int64_t, Function>(left, right);
      }
    }

    if (left_type == Type::String) return std::make_unique<Comparison<StringExpression, Function>>(string(left), string(right));
    if (left_type == Type::Boolean) return std::make_unique<Comparison<BooleanExpression, Function>>(boolean(left), boolean(right));
    if (left_type == Type::Float || right_type == Type::Float) {
      return std::make_unique<Comparison<FloatExpression, Function>>(floating(left), floating(right));
    }
    return std::make_unique<Comparison<IntegerExpression, Function>>(integer(left), integer(right));
  }

  template <class Common, class Function>
  std::unique_ptr<BooleanExpression> numeric_leaves(const Expression& left, const Expression& right) {
    SlotBase* left_slot = read(left);
    switch (slot_kind(*left_slot)) {
      case SlotKind::Integer32: return numeric_right<Common, int32_t, Function>(static_cast<Slot<int32_t>*>(left_slot), right);
      case SlotKind::Integer64: return numeric_right<Common, int64_t, Function>(static_cast<Slot<int64_t>*>(left_slot), right);
      case SlotKind::UnsignedInteger32: return numeric_right<Common, uint32_t, Function>(static_cast<Slot<uint32_t>*>(left_slot), right);
      case SlotKind::Double: return numeric_right<Common, double, Function>(static_cast<Slot<double>*>(left_slot), right);
      case SlotKind::Float: return numeric_right<Common, float, Function>(static_cast<Slot<float>*>(left_slot), right);
      default: throw std::logic_error("script: '" + left.text + "' is not a numeric slot");
    }
  }

  template <class Common, class Left, class Function>
  std::unique_ptr<BooleanExpression> numeric_right(const Slot<Left>* left_slot, const Expression& right) {
    if (right.operation == Operation::Literal) {
      const Common value = right.literal_type == Type::Integer ? static_cast<Common>(right.integer) : static_cast<Common>(right.number);
      return std::make_unique<SlotConstantComparison<Common, Left, Function>>(left_slot, value);
    }

    SlotBase* right_slot = read(right);
    switch (slot_kind(*right_slot)) {
      case SlotKind::Integer32:
        return std::make_unique<SlotSlotComparison<Common, Left, int32_t, Function>>(left_slot, static_cast<Slot<int32_t>*>(right_slot));
      case SlotKind::Integer64:
        return std::make_unique<SlotSlotComparison<Common, Left, int64_t, Function>>(left_slot, static_cast<Slot<int64_t>*>(right_slot));
      case SlotKind::UnsignedInteger32:
        return std::make_unique<SlotSlotComparison<Common, Left, uint32_t, Function>>(left_slot, static_cast<Slot<uint32_t>*>(right_slot));
      case SlotKind::Double:
        return std::make_unique<SlotSlotComparison<Common, Left, double, Function>>(left_slot, static_cast<Slot<double>*>(right_slot));
      case SlotKind::Float:
        return std::make_unique<SlotSlotComparison<Common, Left, float, Function>>(left_slot, static_cast<Slot<float>*>(right_slot));
      default: throw std::logic_error("script: '" + right.text + "' is not a numeric slot");
    }
  }

  template <class T>
  std::unique_ptr<Assignment> integer_assignment(Slot<T>* slot, const Statement& statement) {
    auto value = integer(statement.value);
    switch (statement.operation) {
      case Assign::Set: return std::make_unique<Set<T, IntegerExpression>>(slot, std::move(value));
      case Assign::Add: return std::make_unique<Update<T, IntegerExpression, int64_t, WrappingPlus>>(slot, std::move(value));
      case Assign::Subtract: return std::make_unique<Update<T, IntegerExpression, int64_t, WrappingMinus>>(slot, std::move(value));
      case Assign::Multiply: return std::make_unique<Update<T, IntegerExpression, int64_t, WrappingMultiplies>>(slot, std::move(value));
      case Assign::Divide: return std::make_unique<Update<T, IntegerExpression, int64_t, SafeDivides>>(slot, std::move(value));
    }
    throw std::logic_error("script: unknown assignment");
  }

  template <class T>
  std::unique_ptr<Assignment> float_assignment(Slot<T>* slot, const Statement& statement) {
    auto value = floating(statement.value);
    switch (statement.operation) {
      case Assign::Set: return std::make_unique<Set<T, FloatExpression>>(slot, std::move(value));
      case Assign::Add: return std::make_unique<Update<T, FloatExpression, double, std::plus<>>>(slot, std::move(value));
      case Assign::Subtract: return std::make_unique<Update<T, FloatExpression, double, std::minus<>>>(slot, std::move(value));
      case Assign::Multiply: return std::make_unique<Update<T, FloatExpression, double, std::multiplies<>>>(slot, std::move(value));
      case Assign::Divide: return std::make_unique<Update<T, FloatExpression, double, std::divides<>>>(slot, std::move(value));
    }
    throw std::logic_error("script: unknown assignment");
  }

  const Environment& environment_;
  Blackboard& blackboard_;
};

}  // namespace

CompiledCondition compile_condition(const Expression& condition, const Environment& environment, Blackboard& blackboard) {
  Compiler compiler(environment, blackboard);
  auto expression = compiler.boolean(condition);
  return {std::move(expression), std::move(compiler.reads)};
}

std::vector<std::unique_ptr<Assignment>> compile_script(const std::vector<Statement>& statements, const Environment& environment,
                                                        Blackboard& blackboard) {
  Compiler compiler(environment, blackboard);
  std::vector<std::unique_ptr<Assignment>> assignments;
  for (auto& statement : statements) assignments.push_back(compiler.assignment(statement));
  return assignments;
}

}  // namespace kodama::script
