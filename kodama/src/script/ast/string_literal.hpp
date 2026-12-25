#pragma once
#include <string>
#include <utility>

#include "script/ast/expression.hpp"

namespace kodama::script {

class StringLiteral final : public Expression {
 public:
  StringLiteral(const Location& location, std::string value) : Expression(location), value(std::move(value)) {}

  std::string value;
};

}  // namespace kodama::script
