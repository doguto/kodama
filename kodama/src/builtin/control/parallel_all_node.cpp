#include "builtin/control/parallel_all_node.hpp"

namespace kodama::builtin {

ParallelAllNode::ParallelAllNode(Tree& tree, const std::vector<uint32_t>& children, const int32_t failure_threshold)
    : Node(detail::UsesActionSlot{}), children_(children), results_(children.size(), Status::Idle), failure_threshold_(failure_threshold) {
  strands_.reserve(children.size());
  for (size_t child_index = 0; child_index < children.size(); child_index++) strands_.emplace_back(tree);
}

NodeResult ParallelAllNode::tick() {
  size_t finished = 0;
  int failures = 0;

  const size_t strands_size = strands_.size();
  for (size_t child_index = 0; child_index < strands_size; child_index++) {
    Status& result = results_[child_index];
    if (result == Status::Idle) strands_[child_index].start(children_[child_index]);
    if (result == Status::Idle || result == Status::Running) result = strands_[child_index].tick();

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
  for (size_t child_index = 0; child_index < strands_size; child_index++) {
    strands_[child_index].halt();
    results_[child_index] = Status::Idle;
  }
}

}  // namespace kodama::builtin
