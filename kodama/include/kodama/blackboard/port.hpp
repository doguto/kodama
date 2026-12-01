#pragma once
#include <cstdint>
#include <utility>

#include "kodama/blackboard/slot.hpp"

namespace kodama {

// Ports hold a pointer to a slot resolved at build time.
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
  T& ref() { return s_->value; }  // in-place edit; call touch() afterwards
  void touch() { s_->bump(); }

 private:
  Slot<T>* s_ = nullptr;
};

}  // namespace kodama
