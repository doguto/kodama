#pragma once
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include "kodama/node/binder.hpp"
#include "kodama/node/leaf.hpp"

namespace kodama {

// Node type name -> factory.
class Registry {
 public:
  using Make = std::function<std::unique_ptr<Leaf>(Binder&)>;
  // T must be constructible as T(Binder&)
  template <typename T>
  void add(const std::string& id) {
    makers_[id] = [](Binder& b) -> std::unique_ptr<Leaf> { return std::make_unique<T>(b); };
  }
  void add(const std::string& id, Make m) { makers_[id] = std::move(m); }
  const Make* find(const std::string& id) const {
    auto it = makers_.find(id);
    return it == makers_.end() ? nullptr : &it->second;
  }

 private:
  std::unordered_map<std::string, Make> makers_;
};

}  // namespace kodama
