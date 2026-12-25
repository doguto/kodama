#pragma once
#include <cstdint>

namespace kodama::script::evaluation {

// 整数の演算は 2 の補数で桁あふれさせ、0 除算は 0 にする
struct WrappingPlus {
  int64_t operator()(int64_t left, int64_t right) const { return static_cast<int64_t>(static_cast<uint64_t>(left) + static_cast<uint64_t>(right)); }
};

struct WrappingMinus {
  int64_t operator()(int64_t left, int64_t right) const { return static_cast<int64_t>(static_cast<uint64_t>(left) - static_cast<uint64_t>(right)); }
};

struct WrappingMultiplies {
  int64_t operator()(int64_t left, int64_t right) const { return static_cast<int64_t>(static_cast<uint64_t>(left) * static_cast<uint64_t>(right)); }
};

// 最小値 / -1 はハードウェア例外になるので -1 を分ける
struct SafeDivides {
  int64_t operator()(int64_t left, int64_t right) const {
    if (right == 0) return 0;
    if (right == -1) return static_cast<int64_t>(0 - static_cast<uint64_t>(left));
    return left / right;
  }
};

struct SafeModulus {
  int64_t operator()(int64_t left, int64_t right) const { return right == 0 || right == -1 ? 0 : left % right; }
};

struct WrappingNegate {
  int64_t operator()(int64_t operand) const { return static_cast<int64_t>(0 - static_cast<uint64_t>(operand)); }
};

}  // namespace kodama::script::evaluation
