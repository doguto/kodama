#pragma once
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include "kodama/node/binder.hpp"
#include "kodama/node/leaf.hpp"

namespace kodama {

class Registry {
 public:
  using Make = std::function<std::unique_ptr<Leaf>(Binder&)>;

  // T は T(Binder&) で構築できること
  template <typename T>
  void add(const std::string& id) {
    makers_[id] = [](Binder& b) -> std::unique_ptr<Leaf> { return std::make_unique<T>(b); };
  }

  // 上記のデフォルト手法で Instance を生成できない場合は Instance を生成する lambda を登録する
  void add(const std::string& id, Make m) { makers_[id] = std::move(m); }

  const Make* find(const std::string& id) const {
    auto it = makers_.find(id);
    return it == makers_.end() ? nullptr : &it->second;
  }

 private:
  std::unordered_map<std::string, Make> makers_;
};

}  // namespace kodama
