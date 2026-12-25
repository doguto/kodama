#pragma once
#include "script/ast/expression.hpp"

namespace kodama::script {

class BooleanLiteral final : public Expression {
 public:
  BooleanLiteral(const Location& location, bool value) : Expression(location), value(value) {}

  bool value;
};

}  // namespace kodama::script
