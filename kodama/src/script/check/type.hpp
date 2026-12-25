#pragma once
#include <cstdint>

namespace kodama::script {

enum class Type : uint8_t { Unknown, Integer, Float, Boolean, String };

const char* type_name(Type type);

constexpr bool is_numeric(Type type) { return type == Type::Integer || type == Type::Float; }

}  // namespace kodama::script
