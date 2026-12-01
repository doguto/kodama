#pragma once
#include <cstdint>
#include <utility>

#include "kodama/blackboard/slot.hpp"

namespace kodama {

// スロットはビルド時に解決し、ポインタで保持する。
template <typename T>
class In {
 public:
  In() = default;
  explicit In(const Slot<T>* s) : s_(s) {}
  const T& get() const { return s_->value; }
  const T& operator*() const { return s_->value; }
  const T* operator->() const { return &s_->value; }
  uint32_t version() const { return s_->version; }

 private:
  const Slot<T>* s_ = nullptr;
};

template <typename T>
class Out {
 public:
  Out() = default;
  explicit Out(Slot<T>* s) : s_(s) {}
  void set(const T& v) {
    s_->value = v;
    s_->bump();
  }
  void set(T&& v) {
    s_->value = std::move(v);
    s_->bump();
  }
  T& ref() { return s_->value; }  // 直接編集した後は touch() を呼ぶこと
  void touch() { s_->bump(); }

 private:
  Slot<T>* s_ = nullptr;
};

}  // namespace kodama
