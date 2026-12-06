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

// 定義から Tree を作る入口。
//   TreeBuilder builder;
//   builder.register_node<MoveTo>("MoveTo");
//   builder.register_condition<IsBatteryLow>("IsBatteryLow");
//   auto tree = builder.build(text, "Main");
class TreeBuilder {
 public:
  TreeBuilder();
  ~TreeBuilder();
  TreeBuilder(const TreeBuilder&) = delete;
  TreeBuilder& operator=(const TreeBuilder&) = delete;
  TreeBuilder(TreeBuilder&&) noexcept;
  TreeBuilder& operator=(TreeBuilder&&) noexcept;

  // XML の要素として書く Action と独自デコレータを登録する。ポートは In / Out のメンバで宣言すること。
  // arguments はコピーして持ち、作るたびにコンストラクタへ渡す。参照で渡すなら std::ref で包み、
  // 参照先は Tree より長く生かす。
  // ポートを読み取るため、登録時に1回だけ作って捨てる（コンストラクタに副作用を持たせない）
  //   builder.register_node<Charge>("Charge", std::ref(world));
  template <typename T, typename... Arguments>
  void register_node(const std::string& id, Arguments&&... arguments) {
    static_assert(std::is_base_of_v<Action, T> || std::is_base_of_v<Decorator, T>,
                  "T must derive from kodama::Action or kodama::Decorator (conditions use register_condition)");
    static_assert(std::is_constructible_v<T, const std::decay_t<Arguments>&...>, "T must be constructible from the given arguments");
    add(id,
        [... captured = std::forward<Arguments>(arguments)] { return std::unique_ptr<PortOwner>(new T(captured...)); },
        std::is_base_of_v<Decorator, T> ? NodeCategory::Decorator : NodeCategory::Action);
  }

  // If・While などの式の中で呼ぶ条件を登録する。引数の扱いは register_node と同じ
  //   builder.register_condition<IsBatteryLow>("IsBatteryLow");
  template <typename T, typename... Arguments>
  void register_condition(const std::string& id, Arguments&&... arguments) {
    static_assert(std::is_base_of_v<Condition, T>, "T must derive from kodama::Condition");
    static_assert(std::is_constructible_v<T, const std::decay_t<Arguments>&...>, "T must be constructible from the given arguments");
    add(id, [... captured = std::forward<Arguments>(arguments)] { return std::unique_ptr<PortOwner>(new T(captured...)); }, NodeCategory::Condition);
  }

  // 構築時の最適化（木の書き換えとスロットの配置）を行うか。既定は true。
  // 最適化しても実行結果は変わらないが、ノードの数と名前（Tree::names()・Tracer に見える構造）は変わる。
  // 定義ファイルどおりの構造を見たいときに false にする
  void set_optimization(bool enabled) { enable_optimization_ = enabled; }

  // ファイルの読み込みは利用者に任せる。エンジンの資源管理からバイト列で渡されることが多いため
  // id は入口のツリー。blackboard が空なら新しく作る。file はエラーメッセージに出す名前
  std::unique_ptr<Tree> build(
      std::string_view text,
      std::string_view id,
      std::shared_ptr<Blackboard> blackboard = nullptr,
      const std::string& file = "<string>") const;

  // build が Generator に渡す直前の中間表現（SubTree の展開と最適化を済ませた木）を、人が読む文字列にする。
  // 引数は build と同じ。blackboard は既存のキーの型と、スロット配置から外すキーを決めるためだけに使い、書き換えない
  std::string dump_ir(
      std::string_view text,
      std::string_view id,
      std::shared_ptr<Blackboard> blackboard = nullptr,
      const std::string& file = "<string>") const;

 private:
  void add(const std::string& id, std::function<std::unique_ptr<PortOwner>()> make, NodeCategory category) const;

  std::unique_ptr<NodeCatalog> catalog_;
  bool enable_optimization_ = true;
};

}  // namespace kodama
