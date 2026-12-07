#include "script/ast.hpp"

namespace kodama::script {

const char* type_name(Type type) {
  switch (type) {
    case Type::Unknown: return "unknown";
    case Type::Integer: return "int";
    case Type::Float: return "float";
    case Type::Boolean: return "bool";
    case Type::String: return "string";
  }
  return "?";
}

}  // namespace kodama::script
