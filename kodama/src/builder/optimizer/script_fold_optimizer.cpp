#include "builder/optimizer/script_fold_optimizer.hpp"

#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <utility>

namespace kodama::builder {

using script::Expression;
using script::Operation;
using script::Type;
using script::is_numeric;

namespace {

bool is_literal(const Expression& expression) { return expression.operation == Operation::Literal && !expression.flexible; }

void become_literal(Expression& expression, Type type) {
  expression.operation = Operation::Literal;
  expression.literal_type = type;
  expression.flexible = false;
  expression.children.clear();
  if (type != Type::String) expression.text.clear();
}

void set_boolean(Expression& expression, bool value) {
  become_literal(expression, Type::Boolean);
  expression.boolean = value;
}

void set_integer(Expression& expression, int64_t value) {
  become_literal(expression, Type::Integer);
  expression.integer = value;
}

void set_float(Expression& expression, double value) {
  become_literal(expression, Type::Float);
  expression.number = value;
}

// 式を子の1つで置き換える
void replace_with_child(Expression& expression, size_t index) {
  Expression child = std::move(expression.children[index]);
  expression = std::move(child);
}

double as_float(const Expression& literal) {
  return literal.literal_type == Type::Integer ? static_cast<double>(literal.integer) : literal.number;
}

// 実行時（script/compiler.cpp）と同じく、Switch の case の値を比べる相手の型で読む
Expression resolve_flexible(const Expression& literal, Type type) {
  Expression out = literal;
  out.flexible = false;
  out.literal_type = type;

  if (type == Type::Integer) out.integer = std::strtoll(literal.text.c_str(), nullptr, 10);
  else if (type == Type::Float) out.number = std::strtod(literal.text.c_str(), nullptr);
  else if (type == Type::Boolean) out.boolean = literal.text == "true";

  return out;
}

template <class T>
bool compare(Operation operation, T left, T right) {
  switch (operation) {
    case Operation::Less: return left < right;
    case Operation::LessEqual: return left <= right;
    case Operation::Greater: return left > right;
    case Operation::GreaterEqual: return left >= right;
    case Operation::Equal: return left == right;
    default: return left != right;
  }
}

bool fold_comparison(Expression& expression) {
  const Expression& left = expression.children[0];
  if (!is_literal(left)) return false;

  Expression right = expression.children[1];
  if (right.operation != Operation::Literal) return false;
  if (right.flexible) right = resolve_flexible(right, left.literal_type);

  const Operation operation = expression.operation;
  bool result;

  if (is_numeric(left.literal_type) && is_numeric(right.literal_type)) {
    if (left.literal_type == Type::Integer && right.literal_type == Type::Integer) result = compare(operation, left.integer, right.integer);
    else result = compare(operation, as_float(left), as_float(right));
  } else if (left.literal_type == Type::Boolean && right.literal_type == Type::Boolean) {
    result = compare(operation, left.boolean, right.boolean);
  } else if (left.literal_type == Type::String && right.literal_type == Type::String) {
    result = compare(operation, left.text, right.text);
  } else {
    return false;
  }

  set_boolean(expression, result);
  return true;
}

bool fold_arithmetic(Expression& expression) {
  const Expression& left = expression.children[0];
  const Expression& right = expression.children[1];
  if (!is_literal(left) || !is_literal(right)) return false;
  if (!is_numeric(left.literal_type) || !is_numeric(right.literal_type)) return false;

  if (left.literal_type == Type::Integer && right.literal_type == Type::Integer) {
    // 実行時と同じく 2 の補数で桁あふれさせる
    const uint64_t a = static_cast<uint64_t>(left.integer), b = static_cast<uint64_t>(right.integer);
    const bool overflowing_division = left.integer == std::numeric_limits<int64_t>::min() && right.integer == -1;
    int64_t value;

    switch (expression.operation) {
      case Operation::Add: value = static_cast<int64_t>(a + b); break;
      case Operation::Subtract: value = static_cast<int64_t>(a - b); break;
      case Operation::Multiply: value = static_cast<int64_t>(a * b); break;
      // 0 除算は実行時と同じく 0
      case Operation::Divide:
        if (overflowing_division) return false;
        value = right.integer ? left.integer / right.integer : 0;
        break;
      case Operation::Modulo:
        if (overflowing_division) return false;
        value = right.integer ? left.integer % right.integer : 0;
        break;
      default: return false;
    }

    set_integer(expression, value);
    return true;
  }

  const double a = as_float(left), b = as_float(right);
  double value;

  switch (expression.operation) {
    case Operation::Add: value = a + b; break;
    case Operation::Subtract: value = a - b; break;
    case Operation::Multiply: value = a * b; break;
    case Operation::Divide: value = a / b; break;
    default: return false;
  }

  set_float(expression, value);
  return true;
}

// 子はどちらも bool。式に副作用はないので、決まる側がリテラルなら片方を捨ててよい
bool fold_logical(Expression& expression) {
  const bool is_and = expression.operation == Operation::And;

  // && は false、|| は true で決まる
  const bool deciding = !is_and;

  for (size_t index = 0; index < 2; index++) {
    const bool* value = literal_boolean(expression.children[index]);
    if (!value) continue;

    if (*value == deciding) set_boolean(expression, deciding);
    else replace_with_child(expression, 1 - index);

    return true;
  }

  return false;
}

// 型を変えないよう、両方の枝がリテラルのときだけ畳む（int と float の枝なら float にする）
bool fold_conditional(Expression& expression) {
  const bool* condition = literal_boolean(expression.children[0]);
  if (!condition) return false;

  const Expression& when_true = expression.children[1];
  const Expression& when_false = expression.children[2];
  if (!is_literal(when_true) || !is_literal(when_false)) return false;

  const Type left = when_true.literal_type, right = when_false.literal_type;
  const bool widen = left != right && is_numeric(left) && is_numeric(right);
  if (left != right && !widen) return false;

  const size_t chosen = *condition ? 1 : 2;
  const double widened = as_float(expression.children[chosen]);

  replace_with_child(expression, chosen);
  if (widen) set_float(expression, widened);
  return true;
}

}  // namespace

const bool* literal_boolean(const Expression& expression) {
  if (!is_literal(expression) || expression.literal_type != Type::Boolean) return nullptr;
  return &expression.boolean;
}

bool ScriptFoldOptimizer::optimize(Expression& expression) const {
  bool changed = false;
  for (auto& child : expression.children) {
    changed |= optimize(child);
  }

  switch (expression.operation) {
    case Operation::Literal:
    case Operation::Variable:
    case Operation::Call:
      return changed;

    case Operation::Not:
      if (const bool* value = literal_boolean(expression.children[0])) {
        set_boolean(expression, !*value);
        return true;
      }

      // !!x → x
      if (expression.children[0].operation == Operation::Not) {
        Expression operand = std::move(expression.children[0].children[0]);
        expression = std::move(operand);
        return true;
      }

      return changed;

    case Operation::Negate: {
      const Expression& operand = expression.children[0];
      if (!is_literal(operand)) return changed;

      if (operand.literal_type == Type::Integer) set_integer(expression, static_cast<int64_t>(-static_cast<uint64_t>(operand.integer)));
      else if (operand.literal_type == Type::Float) set_float(expression, -operand.number);
      else return changed;

      return true;
    }

    case Operation::Add:
    case Operation::Subtract:
    case Operation::Multiply:
    case Operation::Divide:
    case Operation::Modulo:
      return fold_arithmetic(expression) || changed;

    case Operation::Less:
    case Operation::LessEqual:
    case Operation::Greater:
    case Operation::GreaterEqual:
    case Operation::Equal:
    case Operation::NotEqual:
      return fold_comparison(expression) || changed;

    case Operation::And:
    case Operation::Or:
      return fold_logical(expression) || changed;

    case Operation::Conditional:
      return fold_conditional(expression) || changed;
  }

  return changed;
}

bool ScriptFoldOptimizer::optimize(std::vector<script::Statement>& statements) const {
  bool changed = false;
  for (auto& statement : statements) {
    changed |= optimize(statement.value);
  }

  return changed;
}

bool ScriptFoldOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* script = ir::as<ir::Script>(*node)) return optimize(script->statements);

  if (auto* decorator = ir::as<ir::Decorator>(*node)) return decorator->condition && optimize(*decorator->condition);

  bool changed = false;
  if (auto* control = ir::as<ir::Control>(*node))
    for (auto& condition : control->cases) changed |= optimize(*condition);
  return changed;
}

}  // namespace kodama::builder
