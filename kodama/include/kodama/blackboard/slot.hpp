#pragma once
#include <cstdint>
#include <typeinfo>
#include <vector>

namespace kodama {

// One blackboard entry. Keyed and anonymous (literal) slots look the same.
struct SlotBase {
  uint32_t version = 0;
  const std::type_info* type = nullptr;
  std::vector<uint8_t*> watchers;  // dirty flags of reactive nodes depending on this slot
  void bump() {
    ++version;
    for (auto* w : watchers) *w = 1;
  }
  virtual ~SlotBase() = default;
};
template <typename T>
struct Slot final : SlotBase {
  T value{};
  Slot() { type = &typeid(T); }
};

}  // namespace kodama
