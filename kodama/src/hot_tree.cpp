#include "kodama/hot_tree.hpp"

namespace kodama {

namespace {
constexpr auto kPollInterval = std::chrono::milliseconds(200);
}

HotTree::HotTree(Load load, std::string watch, const Registry& registry, std::shared_ptr<Blackboard> bb)
    : load_(std::move(load)), watch_(std::move(watch)), registry_(&registry), bb_(std::move(bb)) {
  if (!watch_.empty()) mtime_ = mtime();
  tree_ = std::make_unique<Tree>(load_(), *registry_, bb_);  // 最初の失敗はそのまま投げる
}

std::filesystem::file_time_type HotTree::mtime() const {
  std::error_code ec;
  auto t = std::filesystem::last_write_time(watch_, ec);
  return ec ? std::filesystem::file_time_type{} : t;
}

bool HotTree::poll() {
  auto now = Clock::now();
  if (now < next_check_) return false;
  next_check_ = now + kPollInterval;
  auto t = mtime();
  if (t == mtime_ || t == std::filesystem::file_time_type{}) return false;
  mtime_ = t;
  return reload();
}

bool HotTree::reload() {
  std::unique_ptr<Tree> next;
  try {
    next = std::make_unique<Tree>(load_(), *registry_, bb_);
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
