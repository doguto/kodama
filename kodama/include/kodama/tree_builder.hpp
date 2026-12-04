#pragma once
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/tree.hpp"

namespace kodama {

class NodeCatalog;

// 定義ファイルから Tree を作る入口。
//   TreeBuilder builder;
//   builder.register_node<MoveTo>("MoveTo");
//   auto tree = builder.build("trees.xml");
class TreeBuilder {
 public:
  TreeBuilder();
  ~TreeBuilder();
  TreeBuilder(const TreeBuilder&) = delete;
  TreeBuilder& operator=(const TreeBuilder&) = delete;
  TreeBuilder(TreeBuilder&&) noexcept;
  TreeBuilder& operator=(TreeBuilder&&) noexcept;

  // 葉と独自デコレータを登録する。T はデフォルト構築でき、ポートを In / Out のメンバで宣言すること。
  // ポートを読み取るため、登録時に1回だけ作って捨てる（コンストラクタに副作用を持たせない）
  template <typename T>
  void register_node(const std::string& id) {
    static_assert(std::is_base_of_v<Leaf, T>, "T must derive from kodama::Leaf");
    static_assert(std::is_default_constructible_v<T>, "T must be default constructible");
    register_node(id, [] { return std::unique_ptr<Leaf>(new T()); }, std::is_base_of_v<Decorator, T>);
  }

  // id が空なら main のツリー。blackboard が空なら新しく作る
  std::unique_ptr<Tree> build(const std::string& path, std::string_view id = {}, std::shared_ptr<Blackboard> blackboard = nullptr) const;

  // file はエラーメッセージに出す名前
  std::unique_ptr<Tree> build_from_text(
      std::string_view text,
      std::string_view id = {},
      std::shared_ptr<Blackboard> blackboard = nullptr,
      const std::string& file = "<string>") const;

 private:
  void register_node(const std::string& id, std::function<std::unique_ptr<Leaf>()> make, bool decorator);

  std::unique_ptr<NodeCatalog> catalog_;
};

}  // namespace kodama
