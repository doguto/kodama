#pragma once
#include <charconv>
#include <string>
#include <string_view>
#include <type_traits>

#include "kodama/core/status.hpp"

namespace kodama {

// 独自型は特殊化して static T from(std::string_view) を定義する
template <typename T>
struct Parse;

// 文字列から読める型か。読めない型はポートにリテラルを書けない
template <typename T>
constexpr bool parsable = std::is_same_v<T, std::string> || std::is_arithmetic_v<T> ||
                          requires(std::string_view text) { Parse<T>::from(text); };

// tick 中に変換しないよう、リテラルのポート値はビルド時に一度だけ変換する
template <typename T>
T parse_value(std::string_view text) {
  if constexpr (std::is_same_v<T, std::string>) {
    return std::string(text);
  } else if constexpr (std::is_same_v<T, bool>) {
    if (text == "true" || text == "1") return true;
    if (text == "false" || text == "0") return false;
    throw Error("cannot parse bool: " + std::string(text));
  } else if constexpr (std::is_arithmetic_v<T>) {
    T value{};
    auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
      throw Error("cannot parse number: " + std::string(text));
    }
    return value;
  } else {
    return Parse<T>::from(text);
  }
}

}  // namespace kodama
