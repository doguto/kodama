#pragma once
#include <utility>

#include "script/ast/expression.hpp"

namespace kodama::script {

// condition ? when_true : when_false
class Conditional final : public Expression {
 public:
  Conditional(const Location& location, ExpressionPointer condition, ExpressionPointer when_true, ExpressionPointer when_false)
      : Expression(location), condition(std::move(condition)), when_true(std::move(when_true)), when_false(std::move(when_false)) {}

  ExpressionPointer condition;
  ExpressionPointer when_true;
  ExpressionPointer when_false;
};

}  // namespace kodama::script
