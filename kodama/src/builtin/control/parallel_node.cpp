#include "builtin/control/parallel_node.hpp"

namespace kodama::builtin {

ParallelNode::ParallelNode(Tree& tree, const size_t number_of_children, const int32_t success_threshold, const int32_t failure_threshold)
    : Control(detail::UsesActionSlot{}), results_(number_of_children, Status::Idle), success_threshold_(success_threshold), failure_threshold_(failure_threshold) {
  strands_.reserve(number_of_children);
  for (size_t position = 0; position < number_of_children; position++) strands_.emplace_back(tree);
}

NodeResult ParallelNode::tick() {
  int successes = 0, failures = 0;

  for (size_t position = 0; position < strands_.size(); position++) {
    Status& result = results_[position];
    // しきい値で打ち切られて届かなかった子は積まない
    if (result == Status::Idle) strands_[position].start(child_index(position));
    if (result == Status::Idle || result == Status::Running) result = strands_[position].tick();

    if (result == Status::Success) successes++;
    else if (result == Status::Failure) failures++;

    // 残りの子は tick しない
    if (successes >= success_threshold_ || failures >= failure_threshold_) break;
  }

  if (successes < success_threshold_ && failures < failure_threshold_) return stay();

  const Status status = successes >= success_threshold_ ? Status::Success : Status::Failure;
  halt();
  return done(status);
}

void ParallelNode::halt() {
  for (size_t position = 0; position < strands_.size(); position++) {
    strands_[position].halt();
    results_[position] = Status::Idle;
  }
}

}  // namespace kodama::builtin
