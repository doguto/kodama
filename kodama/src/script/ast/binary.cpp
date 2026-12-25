#include "script/ast/binary.hpp"

namespace kodama::script {

const char* symbol_of(const BinaryOperator binary_operator) {
  switch (binary_operator) {
    case BinaryOperator::Multiply: return "*";
    case BinaryOperator::Divide: return "/";
    case BinaryOperator::Modulo: return "%";
    case BinaryOperator::Add: return "+";
    case BinaryOperator::Subtract: return "-";
    case BinaryOperator::Less: return "<";
    case BinaryOperator::LessEqual: return "<=";
    case BinaryOperator::Greater: return ">";
    case BinaryOperator::GreaterEqual: return ">=";
    case BinaryOperator::Equal: return "==";
    case BinaryOperator::NotEqual: return "!=";
    case BinaryOperator::And: return "&&";
    case BinaryOperator::Or: return "||";
  }
  return "?";
}

}  // namespace kodama::script
