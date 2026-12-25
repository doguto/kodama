#pragma once
#include <cstdint>
#include <utility>

#include "script/ast/expression.hpp"

namespace kodama::script {

enum class BinaryOperator : uint8_t {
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
};

const char* symbol_of(BinaryOperator binary_operator);

class Binary final : public Expression {
 public:
  Binary(const Location& location, BinaryOperator binary_operator, ExpressionPointer left, ExpressionPointer right)
      : Expression(location), binary_operator(binary_operator), left(std::move(left)), right(std::move(right)) {}

  BinaryOperator binary_operator;
  ExpressionPointer left;
  ExpressionPointer right;
};

}  // namespace kodama::script
