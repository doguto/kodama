#include "builtin/control/parallel_all_node.hpp"

namespace kodama::builtin {

ParallelAllNode::ParallelAllNode(Tree& tree, const size_t number_of_children, const int32_t failure_threshold)
    : Control(detail::UsesActionSlot{}), results_(number_of_children, Status::Idle), failure_threshold_(failure_threshold) {
  strands_.reserve(number_of_children);
  for (size_t position = 0; position < number_of_children; position++) strands_.emplace_back(tree);
}

NodeResult ParallelAllNode::tick() {
  size_t finished = 0;
  int failures = 0;

  const size_t strands_size = strands_.size();
  for (size_t position = 0; position < strands_size; position++) {
    Status& result = results_[position];
    if (result == Status::Idle) strands_[position].start(child_index(position));
    if (result == Status::Idle || result == Status::Running) result = strands_[position].tick();

    if (result == Status::Success || result == Status::Failure) finished++;
    if (result == Status::Failure) failures++;
  }

  if (finished < strands_.size()) return stay();

  const Status status = failures >= failure_threshold_ ? Status::Failure : Status::Success;
  halt();
  return done(status);
}

void ParallelAllNode::halt() {
  const size_t strands_size = strands_.size();
  for (size_t position = 0; position < strands_size; position++) {
    strands_[position].halt();
    results_[position] = Status::Idle;
  }
}

}  // namespace kodama::builtin
