#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kodama::script {

enum class Type : uint8_t { Unknown, Int, Double, Bool, String };
const char* type_name(Type t);
constexpr bool is_numeric(Type t) { return t == Type::Int || t == Type::Double; }

struct Loc {
  int line = 0, col = 0;
};

enum class Op : uint8_t { Lit, Var, Neg, Not, Mul, Div, Mod, Add, Sub, Lt, Le, Gt, Ge, Eq, Ne, And, Or, Cond };

struct Expr {
  Op op = Op::Lit;
  Loc loc;
  Type lit = Type::Unknown;  // Op::Lit の型
  int64_t i = 0;
  double d = 0;
  bool b = false;
  std::string s;  // 文字列リテラル、または変数名（Blackboard のキー）
  bool flex = false;  // Switch の case: 比較相手の型に合わせて s を読む
  std::vector<Expr> kids;
};

enum class Assign : uint8_t { Set, Add, Sub, Mul, Div };

struct Stmt {
  std::string var;
  Loc loc;
  Assign op = Assign::Set;
  Expr value;
};

// Condition / Precondition は式1つ、Script は文の列
struct Code {
  std::string file;
  bool condition = false;
  Expr cond;
  std::vector<Stmt> stmts;
};

}  // namespace kodama::script
