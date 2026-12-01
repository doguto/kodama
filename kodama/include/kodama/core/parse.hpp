#pragma once
#include <charconv>
#include <string>
#include <string_view>
#include <type_traits>

#include "kodama/core/status.hpp"

namespace kodama {

// リテラルのポート値の変換。ビルド時に一度だけ行う。
template <typename T>
struct Parse;  // 独自型は特殊化して static T from(std::string_view) を定義する

template <typename T>
T parse_value(std::string_view s) {
  if constexpr (std::is_same_v<T, std::string>) {
    return std::string(s);
  } else if constexpr (std::is_same_v<T, bool>) {
    if (s == "true" || s == "1") return true;
    if (s == "false" || s == "0") return false;
    throw Error("cannot parse bool: " + std::string(s));
  } else if constexpr (std::is_arithmetic_v<T>) {
    T v{};
    auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size())
      throw Error("cannot parse number: " + std::string(s));
    return v;
  } else {
    return Parse<T>::from(s);
  }
}

}  // namespace kodama
