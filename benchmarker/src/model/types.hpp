// ポートの型を実行時に扱うための道具。スタブの葉はこの型でポートを作る
#pragma once
#include <cstdint>
#include <string>
#include <utility>

namespace kb {

enum class VT : uint8_t { Bool, Int, UInt, Double, String, Opaque };

// 独自型（メッセージ型など）の代わり。型名ごとに別の N を割り当て、キーの型の整合だけを保つ
template <int N>
struct Opaque {
  int64_t v = 0;
  bool operator==(const Opaque&) const = default;
};
inline constexpr int kMaxOpaque = 32;

struct PortType {
  VT vt = VT::String;
  int opaque = 0;
  std::string name;  // 元の型名
};

namespace detail {
template <class F, int... I>
void opaque_dispatch(int k, F&& f, std::integer_sequence<int, I...>) {
  ((k == I ? (f.template operator()<Opaque<I>>(), 0) : 0), ...);
}
}  // namespace detail

// t の C++ 型 T で f.template operator()<T>() を呼ぶ
template <class F>
void with_type(const PortType& t, F&& f) {
  switch (t.vt) {
    case VT::Bool: f.template operator()<bool>(); break;
    case VT::Int: f.template operator()<int>(); break;
    case VT::UInt: f.template operator()<unsigned>(); break;
    case VT::Double: f.template operator()<double>(); break;
    case VT::String: f.template operator()<std::string>(); break;
    case VT::Opaque: detail::opaque_dispatch(t.opaque, f, std::make_integer_sequence<int, kMaxOpaque>{}); break;
  }
}

template <class T>
inline void consume(const T& v) {
  asm volatile("" : : "r"(&v) : "memory");
}

// 文字列 -> 値（シナリオの値・リテラル用）。独自型は既定値
template <class T>
T from_text(const std::string& s);

}  // namespace kb
