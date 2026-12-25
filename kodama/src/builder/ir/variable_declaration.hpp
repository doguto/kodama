#pragma once
#include <optional>
#include <string>

#include "kodama/core/location.hpp"
#include "script/check/type.hpp"

namespace kodama::builder::ir {

// <Variable>
struct VariableDeclaration {
  std::string name;
  script::Type type = script::Type::Unknown;
  std::optional<std::string> initial_value;
  Location location;
};

}  // namespace kodama::builder::ir
