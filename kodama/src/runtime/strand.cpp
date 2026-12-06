#include "kodama/detail/runtime/strand.hpp"

#include "kodama/detail/runtime/node.hpp"
#include "kodama/tree.hpp"

namespace kodama {

using runtime::no_child;
using runtime::NodeResult;

Strand::Strand(Tree& tree) : tree_(tree) {
  // 容量を根から葉までの最長チェーンにしておき、tick 中の確保をなくす
  path_.reserve(tree.definition().max_depth);
  checkpoints_.reserve(tree.definition().max_depth);
}

void Strand::set_root_node(const uint32_t root) { push(root); }

void Strand::halt() { truncate(0); }

bool Strand::is_running() const { return !path_.empty(); }

Status Strand::tick() {
  NodeResult result{};
  bool is_action_ticked = false;
  bool interrupted = false;

  // Stack 上の Checkpoint を tick() し、前提条件を確認する
  const size_t checkpoints_size = checkpoints_.size();
  for (size_t checkpoint_index = 0; checkpoint_index < checkpoints_size; checkpoint_index++) {
    const uint32_t position = checkpoints_[checkpoint_index];
    result = tree_.nodes_[path_[position]]->tick(tree_.context_);
    if (result.status == Status::Running && result.next_child == no_child) continue;

    truncate(position + 1);
    interrupted = true;
    break;
  }

  if (!interrupted) {
    runtime::Node& tip = *tree_.nodes_[path_.back()];
    is_action_ticked = tip.used_action;
    result = tip.tick(tree_.context_);
  }

  for (;;) {
    // 次に tick する Node の切り替え
    if (result.next_child != no_child) {
      runtime::Node& node = *tree_.nodes_[result.next_child];
      push(result.next_child);

      if (node.used_action) {
        // 次の tick に先端として tick() する
        if (is_action_ticked) return Status::Running;
        is_action_ticked = true;
      }

      result = node.tick(tree_.context_);
      continue;
    }

    // Running なので Node の切り替えなし
    if (result.status == Status::Running) return Status::Running;

    // Leaf の Action が終了した場合. pop() して stack の上の Node に次の Node を聞く
    pop();
    if (path_.empty()) return result.status;
    result = tree_.nodes_[path_.back()]->next(result.status);
  }
}

void Strand::push(const uint32_t index) {
  if (tree_.nodes_[index]->need_check) checkpoints_.push_back(static_cast<uint32_t>(path_.size()));
  path_.push_back(index);
}

void Strand::pop() {
  path_.pop_back();

  if (!checkpoints_.empty() && checkpoints_.back() == path_.size()) checkpoints_.pop_back();
}

void Strand::truncate(const size_t length) {
  while (path_.size() > length) {
    tree_.nodes_[path_.back()]->halt();
    pop();
  }
}

}  // namespace kodama
