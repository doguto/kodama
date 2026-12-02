// 文字列の値を各型へ
#pragma once
#include <cstdlib>
#include <string>

#include <kodama/core/status.hpp>

#include "model/types.hpp"

namespace kb {

template <class T>
T from_text(const std::string& s) {
  if constexpr (std::is_same_v<T, bool>) {
    if (s == "true" || s == "1") return true;
    if (s == "false" || s == "0") return false;
    throw kodama::Error("not a bool: '" + s + "'");
  } else if constexpr (std::is_same_v<T, std::string>) {
    return s;
  } else if constexpr (std::is_floating_point_v<T>) {
    char* e = nullptr;
    double v = std::strtod(s.c_str(), &e);
    if (e == s.c_str()) throw kodama::Error("not a number: '" + s + "'");
    return (T)v;
  } else if constexpr (std::is_integral_v<T>) {
    char* e = nullptr;
    long long v = std::strtoll(s.c_str(), &e, 10);
    if (e == s.c_str()) throw kodama::Error("not an integer: '" + s + "'");
    return (T)v;
  } else {
    return T{};
  }
}

// <Var> の型名 -> PortType
inline PortType var_type(const std::string& spec) {
  std::string t = spec.substr(0, spec.find('='));
  while (!t.empty() && t.back() == ' ') t.pop_back();
  PortType p;
  if (t == "bool") p.vt = VT::Bool;
  else if (t == "int") p.vt = VT::Int;
  else if (t == "double") p.vt = VT::Double;
  else if (t == "string") p.vt = VT::String;
  else throw kodama::Error("var type must be int, double, bool or string: '" + t + "'");
  return p;
}

}  // namespace kb
