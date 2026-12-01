#include "kodama/reloadable_tree.hpp"

#include "kodama/tree/tree_file.hpp"

namespace kodama {

namespace {
constexpr auto kPollInterval = std::chrono::milliseconds(200);
}

ReloadableTree::ReloadableTree(std::string path, const Registry& registry, Options opt,
                               std::shared_ptr<Blackboard> bb)
    : path_(std::move(path)), registry_(&registry), opt_(std::move(opt)), bb_(std::move(bb)) {
  mtime_ = mtime();
  tree_ = std::make_unique<Tree>(load(), *registry_, bb_);  // 最初の失敗はそのまま投げる
}

std::shared_ptr<const TreeDef> ReloadableTree::load() const {
  auto f = TreeFile::load(path_);
  return opt_.id.empty() ? f.main() : f.get(opt_.id);
}

std::filesystem::file_time_type ReloadableTree::mtime() const {
  std::error_code ec;
  auto t = std::filesystem::last_write_time(path_, ec);
  return ec ? std::filesystem::file_time_type{} : t;
}

bool ReloadableTree::poll() {
  auto now = Clock::now();
  if (now < next_check_) return false;
  next_check_ = now + kPollInterval;
  auto t = mtime();
  if (t == mtime_ || t == std::filesystem::file_time_type{}) return false;
  mtime_ = t;
  return reload();
}

bool ReloadableTree::reload() {
  std::unique_ptr<Tree> next;
  try {
    next = std::make_unique<Tree>(load(), *registry_, bb_);
  } catch (const std::exception& e) {
    error_ = e.what();
    return false;
  }
  error_.clear();
  tree_->halt();
  tree_ = std::move(next);
  generation_++;
  if (on_reload_) on_reload_(*tree_);
  return true;
}

}  // namespace kodama
