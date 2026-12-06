#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "kodama/core/location.hpp"

namespace kodama::script {

enum class Type : uint8_t { Unknown, Integer, Float, Boolean, String };

const char* type_name(Type type);

constexpr bool is_numeric(Type type) { return type == Type::Integer || type == Type::Float; }

enum class Operation : uint8_t {
  Literal,
  Variable,
  Negate,
  Not,
  Multiply,
  Divide,
  Modulo,
  Add,
  Subtract,
  Less,
  LessEqual,
  Greater,
  GreaterEqual,
  Equal,
  NotEqual,
  And,
  Or,
  Conditional,

  // 登録した Condition の呼び出し。text が種別の名前で、引数は arguments
  Call,
};

// Call の引数1つ。ポートの属性と同じく、キーかリテラル
struct CallArgument {
  std::string port;
  bool is_key = false;

  // キーの名前、またはリテラルを書かれたままの文字列
  std::string text;

  Location location;
};

struct Expression {
  Operation operation = Operation::Literal;
  Location location;

  // Operation::Literal の型
  Type literal_type = Type::Unknown;
  int64_t integer = 0;
  double number = 0;
  bool boolean = false;

  // 文字列リテラル、変数名（Blackboard のキー）、または呼び出す Condition の種別
  std::string text;

  // Switch の case: 比較相手の型に合わせて text を読む
  bool flexible = false;

  std::vector<Expression> children;

  std::vector<CallArgument> arguments;
};

enum class Assign : uint8_t { Set, Add, Subtract, Multiply, Divide };

struct Statement {
  std::string variable;
  Location location;
  Assign operation = Assign::Set;
  Expression value;
};

// If / While などの条件は式1つ、Script は文の列
struct Code {
  std::string file;
  bool is_condition = false;
  Expression condition;
  std::vector<Statement> statements;
};

}  // namespace kodama::script
