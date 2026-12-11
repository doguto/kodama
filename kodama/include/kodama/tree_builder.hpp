#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/runtime/action.hpp"
#include "kodama/component/condition.hpp"
#include "kodama/runtime/control.hpp"
#include "kodama/runtime/decorator.hpp"
#include "kodama/runtime/sync_action.hpp"
#include "kodama/tree.hpp"

namespace kodama {

namespace builder {
class NodeCatalog;
}

// 登録した種別がどこに書けるか
enum class NodeCategory : uint8_t { Action, SyncAction, Decorator, Control, Condition };

// 登録した型を、builder が用意した場所に作る。場所は Tree がノードをまとめて置く領域
struct ComponentFactory {
  size_t size;
  size_t alignment;
  std::function<Component*(void* memory)> construct;

  template <typename T, typename... Arguments>
  static ComponentFactory of(Arguments&&... arguments) {
    return {sizeof(T), alignof(T), [... captured = std::forward<Arguments>(arguments)](void* memory) -> Component* {
              return new (memory) T(captured...);
            }};
  }
};

// 定義ファイル 1 つ分。file はエラーメッセージに出す名前
struct TreeSource {
  std::string_view text;
  std::string file = "<string>";
};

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
      std::is_base_of_v<Action, T> || std::is_base_of_v<SyncAction, T> || std::is_base_of_v<Decorator, T> ||
        std::is_base_of_v<Control, T>,
      "T must derive from kodama::Action, kodama::SyncAction, kodama::Decorator or kodama::Control (conditions use register_condition)"
    );
    static_assert(std::is_constructible_v<T, const std::decay_t<Arguments>&...>, "T must be constructible from the given arguments");
    add(
      id,
      ComponentFactory::of<T>(std::forward<Arguments>(arguments)...),
      std::is_base_of_v<Decorator, T>    ? NodeCategory::Decorator
      : std::is_base_of_v<Control, T>    ? NodeCategory::Control
      : std::is_base_of_v<SyncAction, T> ? NodeCategory::SyncAction
                                         : NodeCategory::Action
    );
  }

  template <typename T, typename... Arguments>
  void register_condition(const std::string& id, Arguments&&... arguments) {
    static_assert(std::is_base_of_v<Condition, T>, "T must derive from kodama::Condition");
    static_assert(std::is_constructible_v<T, const std::decay_t<Arguments>&...>, "T must be constructible from the given arguments");
    add(
      id,
      ComponentFactory::of<T>(std::forward<Arguments>(arguments)...),
      NodeCategory::Condition
    );
  }

  void set_optimization(bool enabled) { enable_optimization_ = enabled; }

  // sources は 1 つの集まりとして扱う。SubTree はファイルをまたいで引け、ツリーの id はすべてのファイルで一意
  std::unique_ptr<Tree> build(
    const std::vector<TreeSource>& sources,
    std::string_view id,
    std::shared_ptr<Blackboard> blackboard = nullptr
  ) const;

  // build が Generator に渡す直前の中間表現（SubTree の展開と最適化を済ませた木）を、人が読む文字列にする。
  // 引数は build と同じ。blackboard は既存のキーの型と、スロット配置から外すキーを決めるためだけに使い、書き換えない
  std::string dump_ir(
    const std::vector<TreeSource>& sources,
    std::string_view id,
    std::shared_ptr<Blackboard> blackboard = nullptr
  ) const;

 private:
  void add(const std::string& id, ComponentFactory factory, NodeCategory category) const;

  std::unique_ptr<builder::NodeCatalog> catalog_;
  bool enable_optimization_ = true;
};

}  // namespace kodama
