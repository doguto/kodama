#pragma once
#include <any>
#include <cstddef>
#include <cstdint>
#include <new>
#include <string_view>
#include <typeinfo>
#include <vector>

#include "kodama/core/parse.hpp"

namespace kodama {

struct SlotBase;

// スロットに入れる C++ の型ごとの操作。型名を知らない解析や生成のコードから使う
struct SlotType {
  const std::type_info* type;
  size_t size;
  size_t alignment;

  // memory に Slot<T> を作る
  SlotBase* (*construct)(void* memory);

  // 文字列を読んで値に入れる。読めなければ false。リテラルを持てない型は nullptr
  bool (*parse)(SlotBase& slot, std::string_view text);

  // std::any に入った T を値に入れる（ポートのデフォルト値）
  void (*assign)(SlotBase& slot, const std::any& value);

  const char* name() const { return type->name(); }
};

// キー付きスロットとリテラル用の無名スロットは同じ型で扱う。
struct SlotBase {
  uint32_t version = 0;
  const SlotType* type = nullptr;

  // このスロットに依存する reactive ノードの dirty フラグ
  std::vector<uint8_t*> watchers;

  void bump() {
    ++version;
    for (auto* watcher : watchers) *watcher = 1;
  }

  virtual ~SlotBase() = default;
};

template <typename T>
const SlotType& slot_type();

template <typename T>
struct Slot final : SlotBase {
  T value{};

  Slot() { type = &slot_type<T>(); }
};

namespace slot_operations {

template <typename T>
SlotBase* construct(void* memory) {
  return new (memory) Slot<T>();
}

template <typename T>
bool parse(SlotBase& slot, std::string_view text) {
  try {
    static_cast<Slot<T>&>(slot).value = parse_value<T>(text);
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

template <typename T>
void assign(SlotBase& slot, const std::any& value) {
  if constexpr (std::is_copy_assignable_v<T>) static_cast<Slot<T>&>(slot).value = std::any_cast<const T&>(value);
}

}  // namespace slot_operations

template <typename T>
const SlotType& slot_type() {
  static const SlotType instance{
      &typeid(T),
      sizeof(Slot<T>),
      alignof(Slot<T>),
      &slot_operations::construct<T>,
      [] {
        if constexpr (parsable<T>) return &slot_operations::parse<T>;
        else return static_cast<bool (*)(SlotBase&, std::string_view)>(nullptr);
      }(),
      &slot_operations::assign<T>,
  };
  return instance;
}

}  // namespace kodama
