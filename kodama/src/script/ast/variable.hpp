#pragma once
#include <string>
#include <utility>

#include "script/ast/expression.hpp"

namespace kodama::script {

// Blackboard のキーの値
class Variable final : public Expression {
 public:
  Variable(const Location& location, std::string key) : Expression(location), key(std::move(key)) {}

  std::string key;
};

}  // namespace kodama::script
