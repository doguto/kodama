#pragma once
#include <functional>
#include <memory>
#include <optional>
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

  // 組み込みの AlwaysSuccess / AlwaysFailure。副作用がなく、いつもこの Status を返す。
  // 同じ名前で登録し直すと消える
  std::optional<Status> constant;

  bool has_no_effect() const { return constant.has_value(); }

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

  // 登録済みの id を、いつも status を返す副作用のない葉として扱う
  void mark_constant(const std::string& id, Status status) { schemas_.at(id).constant = status; }

  const NodeSchema* find(const std::string_view id) const {
    const auto found = schemas_.find(std::string(id));
    return found == schemas_.end() ? nullptr : &found->second;
  }

 private:
  std::unordered_map<std::string, NodeSchema> schemas_;
};

}  // namespace kodama
