#pragma once
#include <cstdint>
#include <typeinfo>
#include <vector>

namespace kodama {

// キー付きスロットとリテラル用の無名スロットは同じ型で扱う。
struct SlotBase {
  uint32_t version = 0;
  const std::type_info* type = nullptr;

  // このスロットに依存する reactive ノードの dirty フラグ
  std::vector<uint8_t*> watchers;

  void bump() {
    ++version;
    for (auto* watcher : watchers) *watcher = 1;
  }

  virtual ~SlotBase() = default;
};

template <typename T>
struct Slot final : SlotBase {
  T value{};

  Slot() { type = &typeid(T); }
};

}  // namespace kodama
