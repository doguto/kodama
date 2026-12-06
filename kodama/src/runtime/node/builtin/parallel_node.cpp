#include "runtime/node/builtin/parallel_node.hpp"

namespace kodama::runtime {

ParallelNode::ParallelNode(
    Tree& tree, const bool wait_for_all, const std::vector<uint32_t>& children, const int32_t success_threshold, const int32_t failure_threshold)
    : wait_for_all_(wait_for_all),
      children_(children),
      results_(children.size(), Status::Idle),
      success_threshold_(success_threshold),
      failure_threshold_(failure_threshold) {
  used_action = true;
  strands_.reserve(children.size());
  for (size_t child_index = 0; child_index < children.size(); child_index++) strands_.emplace_back(tree);
}

NodeResult ParallelNode::tick(Context&) {
  int successes = 0, failures = 0;

  for (size_t child_index = 0; child_index < strands_.size(); child_index++) {
    Status& result = results_[child_index];
    // しきい値で打ち切られて届かなかった子は積まない
    if (result == Status::Idle) strands_[child_index].set_root_node(children_[child_index]);
    if (result == Status::Idle || result == Status::Running) result = strands_[child_index].tick();

    if (result == Status::Success) successes++;
    else if (result == Status::Failure) failures++;

    // 残りの子は tick しない
    if (!wait_for_all_ && (successes >= success_threshold_ || failures >= failure_threshold_)) break;
  }

  Status status;
  if (wait_for_all_) {
    if (successes + failures < success_threshold_) return stay();
    status = failures >= failure_threshold_ ? Status::Failure : Status::Success;
  } else {
    if (successes < success_threshold_ && failures < failure_threshold_) return stay();
    status = successes >= success_threshold_ ? Status::Success : Status::Failure;
  }

  halt();
  return done(status);
}

void ParallelNode::halt() {
  for (size_t child_index = 0; child_index < strands_.size(); child_index++) {
    strands_[child_index].halt();
    results_[child_index] = Status::Idle;
  }
}

}  // namespace kodama::runtime
