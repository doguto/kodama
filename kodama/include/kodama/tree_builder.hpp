#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/action.hpp"
#include "kodama/node/condition.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/tree.hpp"

namespace kodama {

class NodeCatalog;

// 登録した種別がどこに書けるか
enum class NodeCategory : uint8_t { Action, Decorator, Condition };

using ComponentFactory = std::function<std::unique_ptr<Component>()>;

class TreeBuilder {
 public:
  TreeBuilder();
  ~TreeBuilder();
  TreeBuilder(const TreeBuilder&) = delete;
  TreeBuilder& operator=(const TreeBuilder&) = delete;
  TreeBuilder(TreeBuilder&&) noexcept;
  TreeBuilder& operator=(TreeBuilder&&) noexcept;

  template <typename T, typename... Arguments>
  void register_node(const std::string& id, Arguments&&... arguments) {
    static_assert(
      std::is_base_of_v<Action, T> || std::is_base_of_v<Decorator, T>,
      "T must derive from kodama::Action or kodama::Decorator (conditions use register_condition)"
    );
    static_assert(std::is_constructible_v<T, const std::decay_t<Arguments>&...>, "T must be constructible from the given arguments");
    add(
      id,
      [... captured = std::forward<Arguments>(arguments)] { return std::unique_ptr<Component>(new T(captured...)); },
      std::is_base_of_v<Decorator, T> ? NodeCategory::Decorator : NodeCategory::Action
    );
  }

  template <typename T, typename... Arguments>
  void register_condition(const std::string& id, Arguments&&... arguments) {
    static_assert(std::is_base_of_v<Condition, T>, "T must derive from kodama::Condition");
    static_assert(std::is_constructible_v<T, const std::decay_t<Arguments>&...>, "T must be constructible from the given arguments");
    add(
      id,
      [... captured = std::forward<Arguments>(arguments)] { return std::unique_ptr<Component>(new T(captured...)); },
      NodeCategory::Condition
    );
  }

  void set_optimization(bool enabled) { enable_optimization_ = enabled; }

  std::unique_ptr<Tree> build(
    std::string_view text,
    std::string_view id,
    std::shared_ptr<Blackboard> blackboard = nullptr,
    const std::string& file = "<string>"
  ) const;

  // build が Generator に渡す直前の中間表現（SubTree の展開と最適化を済ませた木）を、人が読む文字列にする。
  // 引数は build と同じ。blackboard は既存のキーの型と、スロット配置から外すキーを決めるためだけに使い、書き換えない
  std::string dump_ir(
    std::string_view text,
    std::string_view id,
    std::shared_ptr<Blackboard> blackboard = nullptr,
    const std::string& file = "<string>"
  ) const;

 private:
  void add(const std::string& id, ComponentFactory make, NodeCategory category) const;

  std::unique_ptr<NodeCatalog> catalog_;
  bool enable_optimization_ = true;
};

}  // namespace kodama
