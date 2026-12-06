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

void Strand::start(const uint32_t root) { push(root); }

void Strand::halt() { truncate(0); }

bool Strand::is_running() const { return !path_.empty(); }

Status Strand::tick() {
  NodeResult result{};
  bool action_ticked = false;
  bool interrupted = false;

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
    action_ticked = tip.uses_action;
    result = tip.tick(tree_.context_);
  }

  for (;;) {
    if (result.next_child != no_child) {
      runtime::Node& node = *tree_.nodes_[result.next_child];
      push(result.next_child);

      if (node.uses_action) {
        // 次の tick に先端として tick() する
        if (action_ticked) return Status::Running;
        action_ticked = true;
      }

      result = node.tick(tree_.context_);
      continue;
    }

    if (result.status == Status::Running) return Status::Running;

    pop(result.status);
    if (path_.empty()) return result.status;
    result = tree_.nodes_[path_.back()]->next(result.status);
  }
}

void Strand::push(const uint32_t index) {
  if (tree_.nodes_[index]->need_check) checkpoints_.push_back(static_cast<uint32_t>(path_.size()));
  path_.push_back(index);
  tree_.set_status(index, Status::Running);
}

void Strand::pop(const Status status) {
  const uint32_t tip = path_.back();
  path_.pop_back();

  if (!checkpoints_.empty() && checkpoints_.back() == path_.size()) checkpoints_.pop_back();

  tree_.set_status(tip, status);
}

void Strand::truncate(const size_t length) {
  while (path_.size() > length) {
    tree_.nodes_[path_.back()]->halt();
    pop(Status::Idle);
  }
}

}  // namespace kodama
