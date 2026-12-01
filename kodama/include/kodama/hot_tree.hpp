#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "kodama/tree.hpp"

namespace kodama {

// 定義ファイルの更新を検知して Tree を作り直す（開発ビルド用）。
// watch が空なら作り直さない（本番ビルドではこれになる）。
// 作り直しは tick() の頭で行い、実行中のノードは halt してから新しいツリーに切り替える。
// Blackboard は引き継ぐ。読み込みや生成に失敗したら古いツリーで動き続け、last_error() に残す。
class HotTree {
 public:
  using Load = std::function<std::shared_ptr<const TreeDef>()>;

  HotTree(Load load, std::string watch, const Registry& registry,
          std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>());

  Status tick() {
    if (!watch_.empty()) poll();
    return tree_->tick();
  }
  bool poll();  // 更新を確認（間引きあり）。作り直したら true
  bool reload();  // 今すぐ作り直す。成功したら true

  Tree& tree() { return *tree_; }
  const std::string& last_error() const { return error_; }
  uint32_t generation() const { return generation_; }  // 作り直した回数
  void set_on_reload(std::function<void(Tree&)> f) { on_reload_ = std::move(f); }

 private:
  std::filesystem::file_time_type mtime() const;

  Load load_;
  std::string watch_;
  const Registry* registry_;
  std::shared_ptr<Blackboard> bb_;
  std::unique_ptr<Tree> tree_;
  std::filesystem::file_time_type mtime_{};
  Clock::time_point next_check_{};
  std::string error_;
  uint32_t generation_ = 0;
  std::function<void(Tree&)> on_reload_;
};

}  // namespace kodama
