#pragma once
#include <cstdint>
#include <utility>

#include "script/ast/expression.hpp"

namespace kodama::script {

enum class UnaryOperator : uint8_t { Negate, Not };

const char* symbol_of(UnaryOperator unary_operator);

class Unary final : public Expression {
 public:
  Unary(const Location& location, UnaryOperator unary_operator, ExpressionPointer operand)
      : Expression(location), unary_operator(unary_operator), operand(std::move(operand)) {}

  UnaryOperator unary_operator;
  ExpressionPointer operand;
};

}  // namespace kodama::script
