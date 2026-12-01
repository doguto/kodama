#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "kodama/tree.hpp"

namespace kodama {

// 定義ファイルから作る Tree。reload() で作り直せる。
// watch = true なら tick() の頭で（間引いて）更新時刻を見て、変わっていれば自動で作り直す。
// 作り直すときは実行中のノードを halt してから切り替え、Blackboard は引き継ぐ。
// 読み込みや生成に失敗したら古いツリーで動き続け、last_error() に残す。
struct ReloadOptions {
  std::string id;      // 空なら main
  bool watch = false;  // ホットリロード
};

class ReloadableTree {
 public:
  using Options = ReloadOptions;

  ReloadableTree(std::string path, const Registry& registry, Options opt = {},
                 std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>());

  Status tick() {
    if (opt_.watch) poll();
    return tree_->tick();
  }
  bool poll();    // 更新を確認（間引きあり）。作り直したら true
  bool reload();  // 今すぐ作り直す。成功したら true

  Tree& tree() { return *tree_; }
  const std::string& last_error() const { return error_; }
  uint32_t generation() const { return generation_; }  // 作り直した回数
  void set_on_reload(std::function<void(Tree&)> f) { on_reload_ = std::move(f); }

 private:
  std::shared_ptr<const TreeDef> load() const;
  std::filesystem::file_time_type mtime() const;

  std::string path_;
  const Registry* registry_;
  Options opt_;
  std::shared_ptr<Blackboard> bb_;
  std::unique_ptr<Tree> tree_;
  std::filesystem::file_time_type mtime_{};
  Clock::time_point next_check_{};
  std::string error_;
  uint32_t generation_ = 0;
  std::function<void(Tree&)> on_reload_;
};

}  // namespace kodama
