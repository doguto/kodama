#include "script/ast/unary.hpp"

namespace kodama::script {

const char* symbol_of(const UnaryOperator unary_operator) {
  switch (unary_operator) {
    case UnaryOperator::Negate: return "-";
    case UnaryOperator::Not: return "!";
  }
  return "?";
}

}  // namespace kodama::script
