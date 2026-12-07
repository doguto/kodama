#include "kodama/detail/runtime/strand.hpp"

#include <cassert>

#include "kodama/tree.hpp"

namespace kodama {

constexpr uint32_t no_child = NodeResult::no_child;

// 容量を根から葉までの最長チェーンにしておき、tick 中の確保をなくす
Strand::Strand(Tree& tree)
    : tree_(tree), path_(new Node*[tree.max_depth_]), checkpoints_(new uint32_t[tree.max_depth_]) {}

void Strand::start(const uint32_t root) { pending_root_ = root; }

void Strand::halt() {
  pending_root_ = no_child;
  truncate(0);
}

bool Strand::is_running() const { return path_size_ != 0 || pending_root_ != no_child; }

std::vector<uint32_t> Strand::path() const {
  std::vector<uint32_t> out;
  out.reserve(path_size_);
  for (uint32_t position = 0; position < path_size_; position++) out.push_back(path_[position]->index_);
  return out;
}

// 毎 tick 何度も呼ばれる。inline がないと GCC はインライン化しない
inline void Strand::push(Node* const node) {
  if (node->need_check_) checkpoints_[checkpoint_count_++] = path_size_;
  path_[path_size_++] = node;
}

inline void Strand::pop() {
  --path_size_;
  if (checkpoint_count_ != 0 && checkpoints_[checkpoint_count_ - 1] == path_size_) --checkpoint_count_;
}

Status Strand::tick() {
  NodeResult result{};
  bool is_action_ticked = false;

  if (pending_root_ != no_child) {
    // 根も子と同じく、下のループで積んですぐ tick() して入る
    result = {Status::Running, pending_root_};
    pending_root_ = no_child;
  } else {
    bool interrupted = false;

    // Stack 上の Checkpoint を根に近い順に check() し、前提条件を確認する
    const uint32_t checkpoint_count = checkpoint_count_;
    for (uint32_t checkpoint_index = 0; checkpoint_index < checkpoint_count; checkpoint_index++) {
      const uint32_t position = checkpoints_[checkpoint_index];
      const Status status = path_[position]->check();
      if (status == Status::Running) continue;

      truncate(position + 1);
      result = {status};
      interrupted = true;
      break;
    }

    if (!interrupted) {
      Node& head_node = *path_[path_size_ - 1];
      is_action_ticked = head_node.used_action_;
      result = head_node.tick();
    }
  }

  for (;;) {
    // 次に tick する Node の切り替え
    if (result.next_child != no_child) {
      Node* const node = tree_.nodes_[result.next_child].get();
      push(node);

      if (node->used_action_) {
        // 次の tick に先端として tick() する
        if (is_action_ticked) return Status::Running;
        is_action_ticked = true;
      }

      result = node->tick();
      continue;
    }

    // Running なので Node の切り替えなし
    if (result.status == Status::Running) {
      // check() するノードが先端に留まると、次の tick で tick() が入り直しとして呼ばれてしまう
      assert(!path_[path_size_ - 1]->need_check_);
      return Status::Running;
    }

    // Leaf の Action が終了した場合. pop() して stack の上の Node に次の Node を聞く
    pop();
    if (path_size_ == 0) return result.status;
    result = path_[path_size_ - 1]->next(result.status);
  }
}

void Strand::truncate(const size_t length) {
  while (path_size_ > length) {
    path_[path_size_ - 1]->halt();
    pop();
  }
}

}  // namespace kodama
