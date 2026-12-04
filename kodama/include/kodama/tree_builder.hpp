#pragma once
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/tree.hpp"

namespace kodama {

class NodeCatalog;

// 定義ファイルから Tree を作る入口。
//   TreeBuilder builder;
//   builder.register_node<MoveTo>("MoveTo");
//   auto tree = builder.build("trees.xml", "Main");
class TreeBuilder {
 public:
  TreeBuilder();
  ~TreeBuilder();
  TreeBuilder(const TreeBuilder&) = delete;
  TreeBuilder& operator=(const TreeBuilder&) = delete;
  TreeBuilder(TreeBuilder&&) noexcept;
  TreeBuilder& operator=(TreeBuilder&&) noexcept;

  // 葉と独自デコレータを登録する。ポートは In / Out のメンバで宣言すること。
  // arguments はコピーして持ち、葉を作るたびにコンストラクタへ渡す。参照で渡すなら std::ref で包み、
  // 参照先は Tree より長く生かす。
  // ポートを読み取るため、登録時に1回だけ作って捨てる（コンストラクタに副作用を持たせない）
  //   builder.register_node<Charge>("Charge", std::ref(world));
  template <typename T, typename... Arguments>
  void register_node(const std::string& id, Arguments&&... arguments) {
    static_assert(std::is_base_of_v<Leaf, T>, "T must derive from kodama::Leaf");
    static_assert(std::is_constructible_v<T, const std::decay_t<Arguments>&...>, "T must be constructible from the given arguments");
    register_node(
        id,
        [... captured = std::forward<Arguments>(arguments)] { return std::unique_ptr<Leaf>(new T(captured...)); },
        std::is_base_of_v<Decorator, T>);
  }

  // 構築時の最適化（木の書き換えとスロットの配置）を行うか。既定は true。
  // 最適化しても実行結果は変わらないが、ノードの数と名前（Tree::names()・Tracer に見える構造）は変わる。
  // 定義ファイルどおりの構造を見たいときに false にする
  void set_optimization(bool enabled) { optimization_ = enabled; }

  // id は入口のツリー。blackboard が空なら新しく作る
  std::unique_ptr<Tree> build(const std::string& path, std::string_view id, std::shared_ptr<Blackboard> blackboard = nullptr) const;

  // file はエラーメッセージに出す名前
  std::unique_ptr<Tree> build_from_text(
      std::string_view text,
      std::string_view id,
      std::shared_ptr<Blackboard> blackboard = nullptr,
      const std::string& file = "<string>") const;

 private:
  void register_node(const std::string& id, std::function<std::unique_ptr<Leaf>()> make, bool decorator);

  std::unique_ptr<NodeCatalog> catalog_;
  bool optimization_ = true;
};

}  // namespace kodama
