#pragma once
#include <string>
#include <utility>

#include "script/ast/expression.hpp"

namespace kodama::script {

// Switch の case の値。書かれたままの文字列で持ち、比べる相手の型に合わせて読む
class CaseLiteral final : public Expression {
 public:
  CaseLiteral(const Location& location, std::string text) : Expression(location), text(std::move(text)) {}

  std::string text;
};

}  // namespace kodama::script
