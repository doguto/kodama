#pragma once
#include "script/ast/expression.hpp"

namespace kodama::script {

class FloatLiteral final : public Expression {
 public:
  FloatLiteral(const Location& location, double value) : Expression(location), value(value) {}

  double value;
};

}  // namespace kodama::script
