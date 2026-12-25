#pragma once
#include <cstdint>

#include "script/ast/expression.hpp"

namespace kodama::script {

class IntegerLiteral final : public Expression {
 public:
  IntegerLiteral(const Location& location, int64_t value) : Expression(location), value(value) {}

  int64_t value;
};

}  // namespace kodama::script
