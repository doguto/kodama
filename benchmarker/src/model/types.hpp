// ポートの型を実行時に扱うための道具。スタブの葉はこの型でポートを作る
#pragma once
#include <cstdint>
#include <string>
#include <utility>

namespace kodama_bench {

enum class ValueType : uint8_t { Boolean, Integer, UnsignedInteger, Double, String, Opaque };

// 独自型（メッセージ型など）の代わり。型名ごとに別の N を割り当て、キーの型の整合だけを保つ
template <int N>
struct Opaque {
  int64_t value = 0;
  bool operator==(const Opaque&) const = default;
};

inline constexpr int kMaxOpaque = 32;

struct PortType {
  ValueType value_type = ValueType::String;
  int opaque = 0;
  std::string name;
};

namespace detail {

template <class F, int... I>
void opaque_dispatch(int opaque_index, F&& function, std::integer_sequence<int, I...>) {
  ((opaque_index == I ? (function.template operator()<Opaque<I>>(), 0) : 0), ...);
}

}  // namespace detail

// type の C++ 型 T で function.template operator()<T>() を呼ぶ
template <class F>
void with_type(const PortType& type, F&& function) {
  switch (type.value_type) {
    case ValueType::Boolean: function.template operator()<bool>(); break;
    case ValueType::Integer: function.template operator()<int>(); break;
    case ValueType::UnsignedInteger: function.template operator()<unsigned>(); break;
    case ValueType::Double: function.template operator()<double>(); break;
    case ValueType::String: function.template operator()<std::string>(); break;
    case ValueType::Opaque:
      detail::opaque_dispatch(type.opaque, function, std::make_integer_sequence<int, kMaxOpaque>{});
      break;
  }
}

template <class T>
inline void consume(const T& value) {
  asm volatile("" : : "r"(&value) : "memory");
}

// 文字列 -> 値（シナリオの値・リテラル用）。独自型は既定値
template <class T>
T from_text(const std::string& text);

}  // namespace kodama_bench
