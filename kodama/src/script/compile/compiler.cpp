#include "script/compile/compiler.hpp"

#include <functional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>

#include "core/as.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/boolean_literal.hpp"
#include "script/ast/case_literal.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/float_literal.hpp"
#include "script/ast/integer_literal.hpp"
#include "script/ast/string_literal.hpp"
#include "script/ast/unary.hpp"
#include "script/ast/variable.hpp"
#include "script/check/slot_kind.hpp"
#include "script/check/type_checker.hpp"
#include "script/evaluation/arithmetic.hpp"
#include "script/evaluation/assignment.hpp"
#include "script/evaluation/comparison.hpp"
#include "script/evaluation/constant.hpp"
#include "script/evaluation/logical.hpp"
#include "script/evaluation/operators.hpp"
#include "script/evaluation/read.hpp"
#include "script/evaluation/select.hpp"
#include "script/parser/literal_reader.hpp"

namespace kodama::script {

namespace {

using namespace evaluation;

class Compiler {
 public:
  Compiler(const Environment& environment, Blackboard& blackboard, const CallCompiler& call)
      : environment_(environment), blackboard_(blackboard), call_(call) {}

  std::unique_ptr<BooleanEvaluator> boolean(const Expression& expression) {
    if (auto* literal = as<BooleanLiteral>(expression)) return std::make_unique<ConstantBoolean>(literal->value);
    if (auto* variable = as<Variable>(expression)) return std::make_unique<ReadBoolean>(typed_slot<bool>(*variable));
    if (auto* call = as<Call>(expression)) return call_(*call);

    if (auto* unary = as<Unary>(expression); unary && unary->unary_operator == UnaryOperator::Not) {
      return std::make_unique<LogicalNot>(boolean(*unary->operand));
    }

    if (auto* conditional = as<Conditional>(expression)) {
      auto condition = boolean(*conditional->condition);
      auto when_true = boolean(*conditional->when_true);
      auto when_false = boolean(*conditional->when_false);
      return std::make_unique<Select<BooleanEvaluator, bool>>(std::move(condition), std::move(when_true), std::move(when_false));
    }

    if (auto* binary = as<Binary>(expression)) {
      switch (binary->binary_operator) {
        case BinaryOperator::And: return std::make_unique<LogicalAnd>(operands(*binary));
        case BinaryOperator::Or: return std::make_unique<LogicalOr>(operands(*binary));
        case BinaryOperator::Less: return comparison<std::less<>>(*binary);
        case BinaryOperator::LessEqual: return comparison<std::less_equal<>>(*binary);
        case BinaryOperator::Greater: return comparison<std::greater<>>(*binary);
        case BinaryOperator::GreaterEqual: return comparison<std::greater_equal<>>(*binary);
        case BinaryOperator::Equal: return comparison<std::equal_to<>>(*binary);
        case BinaryOperator::NotEqual: return comparison<std::not_equal_to<>>(*binary);
        default: break;
      }
    }

    throw std::logic_error("script: not a bool expression");
  }

  std::unique_ptr<IntegerEvaluator> integer(const Expression& expression) {
    if (auto* literal = as<IntegerLiteral>(expression)) return std::make_unique<ConstantInteger>(literal->value);
    if (auto* variable = as<Variable>(expression)) return read_integer(*variable);

    if (auto* unary = as<Unary>(expression); unary && unary->unary_operator == UnaryOperator::Negate) {
      return std::make_unique<Negation<IntegerEvaluator, int64_t, WrappingNegate>>(integer(*unary->operand));
    }

    if (auto* conditional = as<Conditional>(expression)) {
      auto condition = boolean(*conditional->condition);
      auto when_true = integer(*conditional->when_true);
      auto when_false = integer(*conditional->when_false);
      return std::make_unique<Select<IntegerEvaluator, int64_t>>(std::move(condition), std::move(when_true), std::move(when_false));
    }

    if (auto* binary = as<Binary>(expression)) {
      switch (binary->binary_operator) {
        case BinaryOperator::Add: return integer_arithmetic<WrappingPlus>(*binary);
        case BinaryOperator::Subtract: return integer_arithmetic<WrappingMinus>(*binary);
        case BinaryOperator::Multiply: return integer_arithmetic<WrappingMultiplies>(*binary);
        case BinaryOperator::Divide: return integer_arithmetic<SafeDivides>(*binary);
        case BinaryOperator::Modulo: return integer_arithmetic<SafeModulus>(*binary);
        default: break;
      }
    }

    throw std::logic_error("script: not an int expression");
  }

  // int の式は double にしてから使う
  std::unique_ptr<FloatEvaluator> floating(const Expression& expression) {
    if (type_of(expression, environment_) == Type::Integer) return std::make_unique<IntegerToFloat>(integer(expression));

    if (auto* literal = as<FloatLiteral>(expression)) return std::make_unique<ConstantFloat>(literal->value);
    if (auto* variable = as<Variable>(expression)) return read_float(*variable);

    if (auto* unary = as<Unary>(expression); unary && unary->unary_operator == UnaryOperator::Negate) {
      return std::make_unique<Negation<FloatEvaluator, double, std::negate<>>>(floating(*unary->operand));
    }

    if (auto* conditional = as<Conditional>(expression)) {
      auto condition = boolean(*conditional->condition);
      auto when_true = floating(*conditional->when_true);
      auto when_false = floating(*conditional->when_false);
      return std::make_unique<Select<FloatEvaluator, double>>(std::move(condition), std::move(when_true), std::move(when_false));
    }

    if (auto* binary = as<Binary>(expression)) {
      switch (binary->binary_operator) {
        case BinaryOperator::Add: return float_arithmetic<std::plus<>>(*binary);
        case BinaryOperator::Subtract: return float_arithmetic<std::minus<>>(*binary);
        case BinaryOperator::Multiply: return float_arithmetic<std::multiplies<>>(*binary);
        case BinaryOperator::Divide: return float_arithmetic<std::divides<>>(*binary);
        default: break;
      }
    }

    throw std::logic_error("script: not a float expression");
  }

  std::unique_ptr<StringEvaluator> string(const Expression& expression) {
    if (auto* literal = as<StringLiteral>(expression)) return std::make_unique<ConstantString>(literal->value);
    if (auto* variable = as<Variable>(expression)) return std::make_unique<ReadString>(typed_slot<std::string>(*variable));

    if (auto* conditional = as<Conditional>(expression)) {
      auto condition = boolean(*conditional->condition);
      auto when_true = string(*conditional->when_true);
      auto when_false = string(*conditional->when_false);
      return std::make_unique<Select<StringEvaluator, const std::string&>>(std::move(condition), std::move(when_true), std::move(when_false));
    }

    throw std::logic_error("script: not a string expression");
  }

  std::unique_ptr<Assigner> assignment(const Statement& statement) {
    SlotBase* slot = blackboard_.find(statement.variable);

    switch (slot_kind(*slot)) {
      case SlotKind::Boolean:
        return std::make_unique<Set<bool, BooleanEvaluator>>(static_cast<Slot<bool>*>(slot), boolean(*statement.value));
      case SlotKind::Integer32: return integer_assignment(static_cast<Slot<int32_t>*>(slot), statement);
      case SlotKind::Integer64: return integer_assignment(static_cast<Slot<int64_t>*>(slot), statement);
      case SlotKind::UnsignedInteger32: return integer_assignment(static_cast<Slot<uint32_t>*>(slot), statement);
      case SlotKind::Double: return float_assignment(static_cast<Slot<double>*>(slot), statement);
      case SlotKind::Float: return float_assignment(static_cast<Slot<float>*>(slot), statement);
      case SlotKind::String:
        return std::make_unique<Set<std::string, StringEvaluator>>(static_cast<Slot<std::string>*>(slot), string(*statement.value));
      case SlotKind::None: break;
    }
    throw std::logic_error("script: cannot assign to '" + statement.variable + "'");
  }

 private:
  // 同じ演算子（&& か ||）の入れ子を、左から順に1列に並べる
  std::vector<std::unique_ptr<BooleanEvaluator>> operands(const Binary& binary) {
    std::vector<std::unique_ptr<BooleanEvaluator>> out;
    collect(binary, binary.binary_operator, out);
    return out;
  }

  void collect(const Expression& expression, const BinaryOperator binary_operator, std::vector<std::unique_ptr<BooleanEvaluator>>& out) {
    auto* binary = as<Binary>(expression);
    if (!binary || binary->binary_operator != binary_operator) {
      out.push_back(boolean(expression));
      return;
    }

    collect(*binary->left, binary_operator, out);
    collect(*binary->right, binary_operator, out);
  }

  SlotBase* read(const Variable& variable) { return blackboard_.find(variable.key); }

  template <class T>
  Slot<T>* typed_slot(const Variable& variable) {
    SlotBase* slot = read(variable);
    if (*slot->type->type != typeid(T)) throw std::logic_error("script: '" + variable.key + "' has an unexpected slot type");
    return static_cast<Slot<T>*>(slot);
  }

  std::unique_ptr<IntegerEvaluator> read_integer(const Variable& variable) {
    SlotBase* slot = read(variable);
    switch (slot_kind(*slot)) {
      case SlotKind::Integer32: return std::make_unique<ReadInteger<int32_t>>(static_cast<Slot<int32_t>*>(slot));
      case SlotKind::Integer64: return std::make_unique<ReadInteger<int64_t>>(static_cast<Slot<int64_t>*>(slot));
      case SlotKind::UnsignedInteger32: return std::make_unique<ReadInteger<uint32_t>>(static_cast<Slot<uint32_t>*>(slot));
      default: throw std::logic_error("script: '" + variable.key + "' is not an int slot");
    }
  }

  std::unique_ptr<FloatEvaluator> read_float(const Variable& variable) {
    SlotBase* slot = read(variable);
    switch (slot_kind(*slot)) {
      case SlotKind::Double: return std::make_unique<ReadFloat<double>>(static_cast<Slot<double>*>(slot));
      case SlotKind::Float: return std::make_unique<ReadFloat<float>>(static_cast<Slot<float>*>(slot));
      default: throw std::logic_error("script: '" + variable.key + "' is not a float slot");
    }
  }

  template <class Function>
  std::unique_ptr<IntegerEvaluator> integer_arithmetic(const Binary& binary) {
    return std::make_unique<Arithmetic<IntegerEvaluator, int64_t, Function>>(integer(*binary.left), integer(*binary.right));
  }

  template <class Function>
  std::unique_ptr<FloatEvaluator> float_arithmetic(const Binary& binary) {
    return std::make_unique<Arithmetic<FloatEvaluator, double, Function>>(floating(*binary.left), floating(*binary.right));
  }

  template <class Function>
  std::unique_ptr<BooleanEvaluator> comparison(const Binary& binary) {
    const Expression& left = *binary.left;
    const Type left_type = type_of(left, environment_);

    // Switch の case の値は、比べる相手の型で読む（読めることは検査済み）
    ExpressionPointer right_pointer = binary.right;
    if (auto* case_literal = as<CaseLiteral>(*right_pointer)) {
      right_pointer = read_literal(case_literal->location, case_literal->text, left_type);
    }

    const Expression& right = *right_pointer;
    const Type right_type = type_of(right, environment_);

    if (auto* left_variable = as<Variable>(left)) {
      if (left_type == Type::String) {
        if (auto* literal = as<StringLiteral>(right)) {
          return std::make_unique<SlotConstantComparison<std::string, std::string, Function>>(typed_slot<std::string>(*left_variable), literal->value);
        }
        if (auto* variable = as<Variable>(right)) {
          return std::make_unique<SlotSlotComparison<std::string, std::string, std::string, Function>>(
              typed_slot<std::string>(*left_variable), typed_slot<std::string>(*variable));
        }
      }

      const bool right_is_leaf = as<Variable>(right) || as<IntegerLiteral>(right) || as<FloatLiteral>(right);
      if (is_numeric(left_type) && is_numeric(right_type) && right_is_leaf) {
        if (left_type == Type::Float || right_type == Type::Float) return numeric_leaves<double, Function>(*left_variable, right);
        return numeric_leaves<int64_t, Function>(*left_variable, right);
      }
    }

    if (left_type == Type::String) return std::make_unique<Comparison<StringEvaluator, Function>>(string(left), string(right));
    if (left_type == Type::Boolean) return std::make_unique<Comparison<BooleanEvaluator, Function>>(boolean(left), boolean(right));

    if (left_type == Type::Float || right_type == Type::Float) {
      return std::make_unique<Comparison<FloatEvaluator, Function>>(floating(left), floating(right));
    }
    return std::make_unique<Comparison<IntegerEvaluator, Function>>(integer(left), integer(right));
  }

  template <class Common, class Function>
  std::unique_ptr<BooleanEvaluator> numeric_leaves(const Variable& left, const Expression& right) {
    SlotBase* left_slot = read(left);
    switch (slot_kind(*left_slot)) {
      case SlotKind::Integer32: return numeric_right<Common, int32_t, Function>(static_cast<Slot<int32_t>*>(left_slot), right);
      case SlotKind::Integer64: return numeric_right<Common, int64_t, Function>(static_cast<Slot<int64_t>*>(left_slot), right);
      case SlotKind::UnsignedInteger32: return numeric_right<Common, uint32_t, Function>(static_cast<Slot<uint32_t>*>(left_slot), right);
      case SlotKind::Double: return numeric_right<Common, double, Function>(static_cast<Slot<double>*>(left_slot), right);
      case SlotKind::Float: return numeric_right<Common, float, Function>(static_cast<Slot<float>*>(left_slot), right);
      default: throw std::logic_error("script: '" + left.key + "' is not a numeric slot");
    }
  }

  template <class Common, class Left, class Function>
  std::unique_ptr<BooleanEvaluator> numeric_right(const Slot<Left>* left_slot, const Expression& right) {
    if (auto* literal = as<IntegerLiteral>(right)) {
      return std::make_unique<SlotConstantComparison<Common, Left, Function>>(left_slot, static_cast<Common>(literal->value));
    }
    if (auto* literal = as<FloatLiteral>(right)) {
      return std::make_unique<SlotConstantComparison<Common, Left, Function>>(left_slot, static_cast<Common>(literal->value));
    }

    const Variable& variable = *as<Variable>(right);
    SlotBase* right_slot = read(variable);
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
      default: throw std::logic_error("script: '" + variable.key + "' is not a numeric slot");
    }
  }

  template <class T>
  std::unique_ptr<Assigner> integer_assignment(Slot<T>* slot, const Statement& statement) {
    auto value = integer(*statement.value);
    switch (statement.assignment_operator) {
      case AssignmentOperator::Set: return std::make_unique<Set<T, IntegerEvaluator>>(slot, std::move(value));
      case AssignmentOperator::Add: return std::make_unique<Update<T, IntegerEvaluator, int64_t, WrappingPlus>>(slot, std::move(value));
      case AssignmentOperator::Subtract: return std::make_unique<Update<T, IntegerEvaluator, int64_t, WrappingMinus>>(slot, std::move(value));
      case AssignmentOperator::Multiply: return std::make_unique<Update<T, IntegerEvaluator, int64_t, WrappingMultiplies>>(slot, std::move(value));
      case AssignmentOperator::Divide: return std::make_unique<Update<T, IntegerEvaluator, int64_t, SafeDivides>>(slot, std::move(value));
    }
    throw std::logic_error("script: unknown assignment");
  }

  template <class T>
  std::unique_ptr<Assigner> float_assignment(Slot<T>* slot, const Statement& statement) {
    auto value = floating(*statement.value);
    switch (statement.assignment_operator) {
      case AssignmentOperator::Set: return std::make_unique<Set<T, FloatEvaluator>>(slot, std::move(value));
      case AssignmentOperator::Add: return std::make_unique<Update<T, FloatEvaluator, double, std::plus<>>>(slot, std::move(value));
      case AssignmentOperator::Subtract: return std::make_unique<Update<T, FloatEvaluator, double, std::minus<>>>(slot, std::move(value));
      case AssignmentOperator::Multiply: return std::make_unique<Update<T, FloatEvaluator, double, std::multiplies<>>>(slot, std::move(value));
      case AssignmentOperator::Divide: return std::make_unique<Update<T, FloatEvaluator, double, std::divides<>>>(slot, std::move(value));
    }
    throw std::logic_error("script: unknown assignment");
  }

  const Environment& environment_;
  Blackboard& blackboard_;
  const CallCompiler& call_;
};

}  // namespace

std::unique_ptr<BooleanEvaluator> compile_condition(const Expression& condition, const Environment& environment, Blackboard& blackboard,
                                                     const CallCompiler& call) {
  return Compiler(environment, blackboard, call).boolean(condition);
}

std::vector<std::unique_ptr<Assigner>> compile_script(const std::vector<Statement>& statements, const Environment& environment,
                                                        Blackboard& blackboard, const CallCompiler& call) {
  Compiler compiler(environment, blackboard, call);
  std::vector<std::unique_ptr<Assigner>> assigners;
  for (auto& statement : statements) assigners.push_back(compiler.assignment(statement));
  return assigners;
}

ExpressionPointer evaluate_literals(const Expression& expression) {
  const Environment environment;
  Blackboard blackboard;
  const CallCompiler call;
  Compiler compiler(environment, blackboard, call);

  switch (type_of(expression, environment)) {
    case Type::Boolean: return std::make_shared<BooleanLiteral>(expression.location, compiler.boolean(expression)->evaluate());
    case Type::Integer: return std::make_shared<IntegerLiteral>(expression.location, compiler.integer(expression)->evaluate());
    case Type::Float: return std::make_shared<FloatLiteral>(expression.location, compiler.floating(expression)->evaluate());
    case Type::String: return std::make_shared<StringLiteral>(expression.location, compiler.string(expression)->evaluate());
    case Type::Unknown: break;
  }
  throw std::logic_error("script: ill-typed literals");
}

}  // namespace kodama::script
