#include "script/ast/statement.hpp"

namespace kodama::script {

const char* symbol_of(const AssignmentOperator assignment_operator) {
  switch (assignment_operator) {
    case AssignmentOperator::Set: return ":=";
    case AssignmentOperator::Add: return "+=";
    case AssignmentOperator::Subtract: return "-=";
    case AssignmentOperator::Multiply: return "*=";
    case AssignmentOperator::Divide: return "/=";
  }
  return "?";
}

}  // namespace kodama::script
