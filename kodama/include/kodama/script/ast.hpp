#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kodama::script {

enum class Type : uint8_t { Unknown, Integer, Double, Boolean, String };
const char* type_name(Type type);
constexpr bool is_numeric(Type type) { return type == Type::Integer || type == Type::Double; }

struct Location {
  int line = 0, column = 0;
};

enum class Operation : uint8_t { Literal, Variable, Negate, Not, Multiply, Divide, Modulo, Add, Subtract, Less, LessEqual, Greater, GreaterEqual, Equal, NotEqual, And, Or, Conditional };

struct Expression {
  Operation operation = Operation::Literal;
  Location location;
  Type literal_type = Type::Unknown;  // Operation::Lit の型
  int64_t integer = 0;
  double number = 0;
  bool boolean = false;
  std::string text;  // 文字列リテラル、または変数名（Blackboard のキー）
  bool flexible = false;  // Switch の case: 比較相手の型に合わせて s を読む
  std::vector<Expression> children;
};

enum class Assign : uint8_t { Set, Add, Subtract, Multiply, Divide };

struct Statement {
  std::string variable;
  Location location;
  Assign operation = Assign::Set;
  Expression value;
};

// Condition / Precondition は式1つ、Script は文の列
struct Code {
  std::string file;
  bool is_condition = false;
  Expression condition;
  std::vector<Statement> statements;
};

}  // namespace kodama::script
