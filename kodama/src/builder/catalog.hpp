#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/component/component.hpp"
#include "kodama/tree_builder.hpp"

namespace kodama::builder {

// 登録された種別ごとの、生成関数とポートの型（PortSchema）
struct NodeSchema {
  struct Port {
    std::string name;
    bool output = false;
    const SlotType* type = nullptr;
    bool has_default = false;
  };

  // ReadonlyUse / Use。XML の属性ではなく C++ で決めたキーに結びつける
  struct Use {
    std::string key;
    bool output = false;
    const SlotType* type = nullptr;
  };

  ComponentFactory factory;
  NodeCategory category = NodeCategory::Action;
  std::vector<Port> ports;
  std::vector<Use> uses;

  // 組み込みの AlwaysSuccess / AlwaysFailure。副作用がなく、いつもこの Status を返す。
  // 同じ名前で登録し直すと消える
  std::optional<Status> constant;

  bool has_no_effect() const { return constant.has_value(); }

  const Port* port(std::string_view name) const;
};

class NodeCatalog {
 public:
  template <typename T>
  void add(const std::string& id, NodeCategory category) {
    add(id, ComponentFactory::of<T>(), category);
  }

  // 1つ作ってポートの一覧を読み取る
  void add(const std::string& id, ComponentFactory factory, NodeCategory category);

  // 登録済みの id を、いつも status を返す副作用のない葉として扱う
  void mark_constant(const std::string& id, Status status);

  const NodeSchema* find(std::string_view id) const;

 private:
  std::unordered_map<std::string, NodeSchema> schemas_;
};

// 登録しなくても使える葉: AlwaysSuccess / AlwaysFailure / Sleep milliseconds（Wait は別名）。
// 同じ名前をユーザーが登録した場合はそちらが優先される
void add_builtin_actions(NodeCatalog& catalog);

}  // namespace kodama::builder
