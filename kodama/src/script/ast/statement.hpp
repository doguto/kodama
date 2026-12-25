#pragma once
#include <cstdint>
#include <string>

#include "kodama/core/location.hpp"
#include "script/ast/expression.hpp"

namespace kodama::script {

enum class AssignmentOperator : uint8_t { Set, Add, Subtract, Multiply, Divide };

const char* symbol_of(AssignmentOperator assignment_operator);

// variable := value など、代入1つ
struct Statement {
  Location location;
  std::string variable;
  AssignmentOperator assignment_operator = AssignmentOperator::Set;
  ExpressionPointer value;
};

}  // namespace kodama::script
