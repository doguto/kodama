#pragma once
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/node/leaf.hpp"

namespace kodama {

// 登録された種別ごとの、生成関数とポートの型（PortSchema）
struct NodeSchema {
  struct Port {
    std::string name;
    bool output = false;
    const SlotType* type = nullptr;
    bool has_default = false;
  };

  std::function<std::unique_ptr<Leaf>()> make;
  bool decorator = false;
  std::vector<Port> ports;

  const Port* port(std::string_view name) const {
    for (auto& port : ports)
      if (port.name == name) return &port;
    return nullptr;
  }
};

class NodeCatalog {
 public:
  template <typename T>
  void add(const std::string& id) {
    add(id, [] { return std::unique_ptr<Leaf>(new T()); }, std::is_base_of_v<Decorator, T>);
  }

  // make を1回呼んでポートの一覧を読み取る
  void add(const std::string& id, std::function<std::unique_ptr<Leaf>()> make, bool decorator);

  const NodeSchema* find(std::string_view id) const {
    auto found = schemas_.find(std::string(id));
    return found == schemas_.end() ? nullptr : &found->second;
  }

 private:
  std::unordered_map<std::string, NodeSchema> schemas_;
};

}  // namespace kodama
