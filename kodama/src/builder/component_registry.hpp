#pragma once
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "builder/component_schema.hpp"
#include "kodama/component/component_category.hpp"
#include "kodama/component/component_factory.hpp"

namespace kodama::builder {

class ComponentRegistry {
 public:
  template <typename T>
  void add(const std::string& id, ComponentCategory category) {
    add(id, ComponentFactory::of<T>(), category);
  }

  // 1つ作ってポートの一覧を読み取る
  void add(const std::string& id, ComponentFactory factory, ComponentCategory category);

  // 登録済みの id を、いつも status を返す副作用のない葉として扱う
  void mark_constant(const std::string& id, Status status);

  const ComponentSchema* find(std::string_view id) const;

 private:
  std::unordered_map<std::string, ComponentSchema> schemas_;
};

// 登録しなくても使える葉: AlwaysSuccess / AlwaysFailure / Sleep milliseconds（Wait は別名）。
// 同じ名前をユーザーが登録した場合はそちらが優先される
void add_builtin_actions(ComponentRegistry& registry);

}  // namespace kodama::builder
