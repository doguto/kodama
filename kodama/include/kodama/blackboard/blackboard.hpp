#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/status.hpp"

namespace kodama {

// 名前での検索はビルド時専用。tick 中はポインタでアクセスする。
class Blackboard {
 public:
  Blackboard() = default;
  Blackboard(const Blackboard&) = delete;
  Blackboard& operator=(const Blackboard&) = delete;
  ~Blackboard();

  template <typename T>
  Slot<T>* slot(const std::string& key) {
    return static_cast<Slot<T>*>(slot(key, slot_type<T>()));
  }

  // 無ければ作る。あれば型を確かめる
  SlotBase* slot(const std::string& key, const SlotType& type);

  template <typename T>
  Slot<T>* anonymous(T value) {
    auto* created = static_cast<Slot<T>*>(anonymous(slot_type<T>()));
    created->value = std::move(value);
    return created;
  }

  SlotBase* anonymous(const SlotType& type);

  // まだ無いキーのスロットを、1つの連続した領域にまとめて作る
  void allocate(const std::vector<std::pair<std::string, const SlotType*>>& keys);

  template <typename T>
  void set(const std::string& key, T value) {
    auto* target = slot<T>(key);
    target->value = std::move(value);
    target->bump();
  }

  template <typename T>
  const T& get(const std::string& key) {
    return slot<T>(key)->value;
  }

  bool has(const std::string& key) const { return index_.count(key) != 0; }

  SlotBase* find(const std::string& key) const {
    auto found = index_.find(key);
    return found == index_.end() ? nullptr : found->second;
  }

  // キーとスロットの一覧（ビルド時の解析用）
  const std::unordered_map<std::string, SlotBase*>& slots() const { return index_; }

 private:
  struct Block {
    void* memory;
    size_t alignment;
    std::vector<SlotBase*> slots;
  };

  SlotBase* create(const SlotType& type);

  std::vector<Block> blocks_;
  std::unordered_map<std::string, SlotBase*> index_;
};

}  // namespace kodama
