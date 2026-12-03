// 文字列の値を各型へ
#pragma once
#include <cstdlib>
#include <string>

#include <kodama/core/status.hpp>

#include "model/types.hpp"

namespace kodama_bench {

template <class T>
T from_text(const std::string& text) {
  if constexpr (std::is_same_v<T, bool>) {
    if (text == "true" || text == "1") return true;
    if (text == "false" || text == "0") return false;
    throw kodama::Error("not a bool: '" + text + "'");
  } else if constexpr (std::is_same_v<T, std::string>) {
    return text;
  } else if constexpr (std::is_floating_point_v<T>) {
    char* parsed_end = nullptr;
    double value = std::strtod(text.c_str(), &parsed_end);
    if (parsed_end == text.c_str()) throw kodama::Error("not a number: '" + text + "'");
    return (T)value;
  } else if constexpr (std::is_integral_v<T>) {
    char* parsed_end = nullptr;
    long long value = std::strtoll(text.c_str(), &parsed_end, 10);
    if (parsed_end == text.c_str()) throw kodama::Error("not an integer: '" + text + "'");
    return (T)value;
  } else {
    return T{};
  }
}

// <Variable> の型名 -> PortType
inline PortType variable_type(const std::string& specification) {
  std::string type_text = specification.substr(0, specification.find('='));
  while (!type_text.empty() && type_text.back() == ' ') type_text.pop_back();

  PortType type;
  if (type_text == "bool") type.value_type = ValueType::Boolean;
  else if (type_text == "int") type.value_type = ValueType::Integer;
  else if (type_text == "double") type.value_type = ValueType::Double;
  else if (type_text == "string") type.value_type = ValueType::String;
  else throw kodama::Error("var type must be int, double, bool or string: '" + type_text + "'");

  return type;
}

}  // namespace kodama_bench
