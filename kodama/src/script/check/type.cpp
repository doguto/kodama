#include "script/check/type.hpp"

namespace kodama::script {

const char* type_name(const Type type) {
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
