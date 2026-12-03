#pragma once
#include <cstdint>
#include <utility>

#include "kodama/blackboard/slot.hpp"

namespace kodama {

// tick 中に名前で引かないよう、スロットはビルド時に解決してポインタで保持する。
template <typename T>
class In {
 public:
  In() = default;
  explicit In(const Slot<T>* slot) : slot_(slot) {}

  const T& get() const { return slot_->value; }
  const T& operator*() const { return slot_->value; }
  const T* operator->() const { return &slot_->value; }
  uint32_t version() const { return slot_->version; }

 private:
  const Slot<T>* slot_ = nullptr;
};

template <typename T>
class Out {
 public:
  Out() = default;
  explicit Out(Slot<T>* slot) : slot_(slot) {}

  void set(const T& value) {
    slot_->value = value;
    slot_->bump();
  }

  void set(T&& value) {
    slot_->value = std::move(value);
    slot_->bump();
  }

  // 直接編集するとバージョンが上がらないので、編集後に touch() を呼ぶこと
  T& reference() { return slot_->value; }
  void touch() { slot_->bump(); }

 private:
  Slot<T>* slot_ = nullptr;
};

}  // namespace kodama
