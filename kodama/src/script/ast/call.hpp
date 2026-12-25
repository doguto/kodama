#pragma once
#include <string>
#include <utility>
#include <vector>

#include "script/ast/expression.hpp"

namespace kodama::script {

// Call の引数1つ。ポートの属性と同じく、キーかリテラル
struct CallArgument {
  std::string port;
  bool is_key = false;

  // キーの名前、またはリテラルを書かれたままの文字列
  std::string text;

  Location location;
};

// 登録した Condition の呼び出し
class Call final : public Expression {
 public:
  Call(const Location& location, std::string condition, std::vector<CallArgument> arguments)
      : Expression(location), condition(std::move(condition)), arguments(std::move(arguments)) {}

  // 登録した名前
  std::string condition;
  std::vector<CallArgument> arguments;
};

}  // namespace kodama::script
