#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/status.hpp"

namespace kodama {

// 名前での検索はビルド時専用。tick 中はポインタでアクセスする。
class Blackboard {
 public:
  template <typename T>
  Slot<T>* slot(const std::string& key) {
    auto it = index_.find(key);
    if (it != index_.end()) {
      auto* base = slots_[it->second].get();
      if (*base->type != typeid(T))
        throw Error("blackboard key '" + key + "' type mismatch: " + base->type->name() + " vs " +
                    typeid(T).name());
      return static_cast<Slot<T>*>(base);
    }
    auto s = std::make_unique<Slot<T>>();
    auto* raw = s.get();
    index_.emplace(key, slots_.size());
    slots_.push_back(std::move(s));
    return raw;
  }
  template <typename T>
  Slot<T>* anonymous(T v) {
    auto s = std::make_unique<Slot<T>>();
    s->value = std::move(v);
    auto* raw = s.get();
    slots_.push_back(std::move(s));
    return raw;
  }
  template <typename T>
  void set(const std::string& key, T v) {
    auto* s = slot<T>(key);
    s->value = std::move(v);
    s->bump();
  }
  template <typename T>
  const T& get(const std::string& key) {
    return slot<T>(key)->value;
  }
  bool has(const std::string& key) const { return index_.count(key) != 0; }
  SlotBase* find(const std::string& key) const {
    auto it = index_.find(key);
    return it == index_.end() ? nullptr : slots_[it->second].get();
  }

 private:
  std::vector<std::unique_ptr<SlotBase>> slots_;
  std::unordered_map<std::string, size_t> index_;
};

}  // namespace kodama
