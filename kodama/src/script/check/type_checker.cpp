#include "script/check/type_checker.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "core/as.hpp"
#include "kodama/core/status.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/boolean_literal.hpp"
#include "script/ast/case_literal.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/float_literal.hpp"
#include "script/ast/integer_literal.hpp"
#include "script/ast/string_literal.hpp"
#include "script/ast/unary.hpp"
#include "script/ast/variable.hpp"

namespace kodama::script {

namespace {

bool parses_as(const std::string& text, Type type) {
  if (type == Type::String) return true;
  if (type == Type::Boolean) return text == "true" || text == "false";

  const char* text_end = text.data() + text.size();

  if (type == Type::Integer) {
    int64_t value;
    auto [parsed_end, error_code] = std::from_chars(text.data(), text_end, value);
    return error_code == std::errc() && parsed_end == text_end;
  }

  if (type == Type::Float) {
    char* end = nullptr;
    std::strtod(text.c_str(), &end);
    return !text.empty() && end == text_end;
  }

  return false;
}

struct Checker {
  const Environment& environment;

  // 型の誤りで例外を投げる
  bool strict;

  // 未定義の変数で例外を投げる
  bool final;

  [[noreturn]] void fail(Location location, const std::string& message) const {
    throw Error(to_string(location) + ": " + message);
  }

  Type bad(Location location, const std::string& message) const {
    if (strict) fail(location, message);
    return Type::Unknown;
  }

  Type variable(const std::string& name, Location location) const {
    auto found = environment.find(name);
    if (found != environment.end() && found->second.type != Type::Unknown) return found->second.type;

    if (final) {
      fail(location, "nothing defines '" + name + "' (declare it with <Variable> if it is set from outside the tree)");
    }

    return Type::Unknown;
  }

  Type of(const Expression& expression) const {
    if (as<IntegerLiteral>(expression)) return Type::Integer;
    if (as<FloatLiteral>(expression)) return Type::Float;
    if (as<BooleanLiteral>(expression)) return Type::Boolean;
    if (as<StringLiteral>(expression) || as<CaseLiteral>(expression)) return Type::String;
    if (auto* read = as<Variable>(expression)) return variable(read->key, read->location);
    if (auto* unary = as<Unary>(expression)) return of_unary(*unary);
    if (auto* binary = as<Binary>(expression)) return of_binary(*binary);
    if (auto* conditional = as<Conditional>(expression)) return of_conditional(*conditional);

    // Call。引数はポートなので、型は Analyzer がポートの型で検査する
    return Type::Boolean;
  }

  Type of_unary(const Unary& unary) const {
    const Type type = of(*unary.operand);

    if (unary.unary_operator == UnaryOperator::Negate) {
      if (type == Type::Unknown || is_numeric(type)) return type;
      return bad(unary.location, std::string("cannot negate ") + type_name(type));
    }

    if (type != Type::Unknown && type != Type::Boolean) return bad(unary.location, std::string("'!' needs bool, got ") + type_name(type));
    return Type::Boolean;
  }

  Type of_binary(const Binary& binary) const {
    switch (binary.binary_operator) {
      case BinaryOperator::Multiply:
      case BinaryOperator::Divide:
      case BinaryOperator::Modulo:
      case BinaryOperator::Add:
      case BinaryOperator::Subtract:
        return of_arithmetic(binary);

      case BinaryOperator::Less:
      case BinaryOperator::LessEqual:
      case BinaryOperator::Greater:
      case BinaryOperator::GreaterEqual:
        check_order(binary);
        return Type::Boolean;

      case BinaryOperator::Equal:
      case BinaryOperator::NotEqual:
        check_equality(binary);
        return Type::Boolean;

      case BinaryOperator::And:
      case BinaryOperator::Or:
        check_logical(binary, *binary.left);
        check_logical(binary, *binary.right);
        return Type::Boolean;
    }
    return Type::Unknown;
  }

  Type of_arithmetic(const Binary& binary) const {
    const Type left = of(*binary.left);
    const Type right = of(*binary.right);

    if ((left != Type::Unknown && !is_numeric(left)) || (right != Type::Unknown && !is_numeric(right))) {
      return bad(binary.location, std::string("arithmetic on ") + type_name(left) + " and " + type_name(right));
    }

    if (binary.binary_operator == BinaryOperator::Modulo && (left == Type::Float || right == Type::Float)) {
      return bad(binary.location, "'%' needs int operands");
    }

    if (left == Type::Unknown || right == Type::Unknown) return Type::Unknown;
    return (left == Type::Float || right == Type::Float) ? Type::Float : Type::Integer;
  }

  void check_order(const Binary& binary) const {
    const Type left = of(*binary.left);
    const Type right = of(*binary.right);

    if ((left != Type::Unknown && !is_numeric(left)) || (right != Type::Unknown && !is_numeric(right))) {
      bad(binary.location, std::string("cannot order ") + type_name(left) + " and " + type_name(right));
    }
  }

  void check_equality(const Binary& binary) const {
    const Type left = of(*binary.left);

    if (auto* case_literal = as<CaseLiteral>(*binary.right)) {
      if (left != Type::Unknown && !parses_as(case_literal->text, left)) {
        bad(case_literal->location, "case '" + case_literal->text + "' is not a " + type_name(left));
      }
      return;
    }

    const Type right = of(*binary.right);
    const bool comparable = left == right || (is_numeric(left) && is_numeric(right));

    if (left != Type::Unknown && right != Type::Unknown && !comparable) {
      bad(binary.location, std::string("cannot compare ") + type_name(left) + " with " + type_name(right));
    }
  }

  void check_logical(const Binary& binary, const Expression& operand) const {
    const Type type = of(operand);
    if (type == Type::Unknown || type == Type::Boolean) return;

    bad(operand.location, std::string("'") + symbol_of(binary.binary_operator) + "' needs bool, got " + type_name(type));
  }

  Type of_conditional(const Conditional& conditional) const {
    const Type condition = of(*conditional.condition);
    const Type when_true = of(*conditional.when_true);
    const Type when_false = of(*conditional.when_false);

    if (condition != Type::Unknown && condition != Type::Boolean) {
      bad(conditional.condition->location, std::string("condition must be bool, got ") + type_name(condition));
    }

    if (when_true == Type::Unknown || when_false == Type::Unknown) return Type::Unknown;
    if (when_true == when_false) return when_true;
    if (is_numeric(when_true) && is_numeric(when_false)) return Type::Float;

    return bad(conditional.location, std::string("branches have different types: ") + type_name(when_true) + " and " + type_name(when_false));
  }

  void assign(const Statement& statement) const {
    Type value_type = of(*statement.value);
    auto found = environment.find(statement.variable);
    Type variable_type = found == environment.end() ? Type::Unknown : found->second.type;

    if (statement.assignment_operator == AssignmentOperator::Set) {
      if (variable_type == Type::Unknown) {
        if (final) variable(statement.variable, statement.location);
        return;
      }

      const bool widens = variable_type == Type::Float && value_type == Type::Integer;
      if (value_type == Type::Unknown || value_type == variable_type || widens) return;

      bad(statement.value->location, std::string("cannot assign ") + type_name(value_type) + " to '" + statement.variable + "' (" +
                                        type_name(variable_type) + ")");
      return;
    }

    if (variable_type == Type::Unknown) {
      if (strict || final) variable(statement.variable, statement.location);
      return;
    }

    if (!is_numeric(variable_type)) {
      bad(statement.location, "'" + statement.variable + "' is " + type_name(variable_type) + ", not a number");
      return;
    }

    if (value_type == Type::Unknown) return;

    if (!is_numeric(value_type) || (variable_type == Type::Integer && value_type == Type::Float)) {
      bad(statement.value->location, std::string("cannot apply ") + type_name(value_type) + " to '" + statement.variable + "' (" +
                                        type_name(variable_type) + ")");
    }
  }
};

}  // namespace

Type type_of(const Expression& expression, const Environment& environment) {
  return Checker{environment, false, false}.of(expression);
}

void infer(
  const std::vector<ExpressionPointer>& conditions,
  const std::vector<Statement>& statements,
  Environment& environment,
  const bool final
) {
  // 代入の右辺の型で左辺の型を決める。int <- float は float に広げる
  for (bool changed = true; changed;) {
    changed = false;
    const Checker checker{environment, false, false};

    for (const Statement& statement : statements) {
      const Type value_type = checker.of(*statement.value);
      if (value_type == Type::Unknown) continue;

      if (statement.assignment_operator != AssignmentOperator::Set) {
        // x += 0.5 も int の x を float に広げる
        auto found = environment.find(statement.variable);
        if (found != environment.end() && !found->second.fixed && found->second.type == Type::Integer && value_type == Type::Float) {
          found->second.type = Type::Float;
          changed = true;
        }
        continue;
      }

      VariableType& variable = environment[statement.variable];
      if (variable.fixed) continue;

      if (variable.type == Type::Unknown || (variable.type == Type::Integer && value_type == Type::Float)) {
        variable.type = value_type;
        changed = true;
      }
    }
  }

  const Checker checker{environment, true, final};

  for (const ExpressionPointer& condition : conditions) {
    const Type type = checker.of(*condition);
    if (type != Type::Unknown && type != Type::Boolean) {
      checker.fail(condition->location, std::string("condition must be bool, got ") + type_name(type));
    }
  }

  for (const Statement& statement : statements) checker.assign(statement);
}

}  // namespace kodama::script
