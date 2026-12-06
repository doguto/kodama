#include "script/check.hpp"

#include <charconv>
#include <cstdlib>

#include "kodama/core/status.hpp"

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
  const Code& code;

  // 型の誤りで例外を投げる
  bool strict;

  // 未定義の変数で例外を投げる
  bool final;

  [[noreturn]] void fail(Location location, const std::string& message) const {
    throw Error(code.file + ":" + std::to_string(location.line) + ":" + std::to_string(location.column) + ": " + message);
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
    switch (expression.operation) {
      case Operation::Literal:
        return expression.literal_type;

      case Operation::Variable:
        return variable(expression.text, expression.location);

      case Operation::Negate: {
        Type type = of(expression.children[0]);
        if (type == Type::Unknown || is_numeric(type)) return type;
        return bad(expression.location, std::string("cannot negate ") + type_name(type));
      }

      case Operation::Not: {
        Type type = of(expression.children[0]);
        if (type != Type::Unknown && type != Type::Boolean) {
          return bad(expression.location, std::string("'!' needs bool, got ") + type_name(type));
        }
        return Type::Boolean;
      }

      case Operation::Add:
      case Operation::Subtract:
      case Operation::Multiply:
      case Operation::Divide:
      case Operation::Modulo: {
        Type left = of(expression.children[0]);
        Type right = of(expression.children[1]);

        if ((left != Type::Unknown && !is_numeric(left)) || (right != Type::Unknown && !is_numeric(right))) {
          return bad(expression.location, std::string("arithmetic on ") + type_name(left) + " and " + type_name(right));
        }
        if (expression.operation == Operation::Modulo && (left == Type::Float || right == Type::Float)) {
          return bad(expression.location, "'%' needs int operands");
        }

        if (left == Type::Unknown || right == Type::Unknown) return Type::Unknown;
        return (left == Type::Float || right == Type::Float) ? Type::Float : Type::Integer;
      }

      case Operation::Less:
      case Operation::LessEqual:
      case Operation::Greater:
      case Operation::GreaterEqual: {
        Type left = of(expression.children[0]);
        Type right = of(expression.children[1]);

        if ((left != Type::Unknown && !is_numeric(left)) || (right != Type::Unknown && !is_numeric(right))) {
          bad(expression.location, std::string("cannot order ") + type_name(left) + " and " + type_name(right));
        }

        return Type::Boolean;
      }

      case Operation::Equal:
      case Operation::NotEqual: {
        const Expression& right_expression = expression.children[1];

        if (right_expression.flexible) {
          Type left = of(expression.children[0]);
          if (left != Type::Unknown && !parses_as(right_expression.text, left)) {
            bad(right_expression.location, "case '" + right_expression.text + "' is not a " + type_name(left));
          }
          return Type::Boolean;
        }

        Type left = of(expression.children[0]);
        Type right = of(right_expression);
        const bool comparable = left == right || (is_numeric(left) && is_numeric(right));

        if (left != Type::Unknown && right != Type::Unknown && !comparable) {
          bad(expression.location, std::string("cannot compare ") + type_name(left) + " with " + type_name(right));
        }

        return Type::Boolean;
      }

      case Operation::And:
      case Operation::Or: {
        const char* operator_text = expression.operation == Operation::And ? "'&&'" : "'||'";

        for (auto& child : expression.children) {
          Type type = of(child);
          if (type != Type::Unknown && type != Type::Boolean) {
            bad(child.location, std::string(operator_text) + " needs bool, got " + type_name(type));
          }
        }

        return Type::Boolean;
      }

      case Operation::Conditional: {
        Type condition = of(expression.children[0]);
        Type left = of(expression.children[1]);
        Type right = of(expression.children[2]);

        if (condition != Type::Unknown && condition != Type::Boolean) {
          bad(expression.children[0].location, std::string("condition must be bool, got ") + type_name(condition));
        }

        if (left == Type::Unknown || right == Type::Unknown) return Type::Unknown;
        if (left == right) return left;
        if (is_numeric(left) && is_numeric(right)) return Type::Float;

        return bad(expression.location, std::string("branches have different types: ") + type_name(left) + " and " + type_name(right));
      }

      // 引数はポートなので、型は Analyzer がポートの型で検査する
      case Operation::Call:
        return Type::Boolean;
    }

    return Type::Unknown;
  }

  void assign(const Statement& statement) const {
    Type value_type = of(statement.value);
    auto found = environment.find(statement.variable);
    Type variable_type = found == environment.end() ? Type::Unknown : found->second.type;

    if (statement.operation == Assign::Set) {
      if (variable_type == Type::Unknown) {
        if (final) variable(statement.variable, statement.location);
        return;
      }

      const bool widens = variable_type == Type::Float && value_type == Type::Integer;
      if (value_type == Type::Unknown || value_type == variable_type || widens) return;

      bad(statement.value.location, std::string("cannot assign ") + type_name(value_type) + " to '" + statement.variable + "' (" +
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
      bad(statement.value.location, std::string("cannot apply ") + type_name(value_type) + " to '" + statement.variable + "' (" +
                                        type_name(variable_type) + ")");
    }
  }
};

}  // namespace

Type type_of(const Expression& expression, const Environment& environment) {
  static const Code dummy;
  return Checker{environment, dummy, false, false}.of(expression);
}

void collect_variables(const Code& code, const std::function<void(const std::string&)>& visit) {
  std::function<void(const Expression&)> walk = [&](const Expression& expression) {
    if (expression.operation == Operation::Variable) visit(expression.text);
    for (auto& child : expression.children) walk(child);
  };

  if (code.is_condition) walk(code.condition);

  for (auto& statement : code.statements) {
    visit(statement.variable);
    walk(statement.value);
  }
}

void infer(const std::vector<const Code*>& codes, Environment& environment, bool final) {
  // 代入の右辺の型で左辺の型を決める。int <- float は float に広げる
  for (bool changed = true; changed;) {
    changed = false;

    for (const Code* code : codes) {
      Checker checker{environment, *code, false, false};

      for (auto& statement : code->statements) {
        Type value_type = checker.of(statement.value);
        if (value_type == Type::Unknown) continue;

        if (statement.operation != Assign::Set) {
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
  }

  for (const Code* code : codes) {
    Checker checker{environment, *code, true, final};

    if (code->is_condition) {
      Type type = checker.of(code->condition);
      if (type != Type::Unknown && type != Type::Boolean) {
        checker.fail(code->condition.location, std::string("condition must be bool, got ") + type_name(type));
      }
    }

    for (auto& statement : code->statements) checker.assign(statement);
  }
}

}  // namespace kodama::script
