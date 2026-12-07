#include "builtin/control/sequence_node.hpp"

namespace kodama::builtin {

SequenceNode::SequenceNode(std::vector<uint32_t> children, const bool memory)
    : children_(std::move(children)), memory_(memory) {}

NodeResult SequenceNode::tick(Context&) {
  if (children_.empty()) return done(Status::Success);
  return running_child(children_[position_]);
}

NodeResult SequenceNode::next(const Status child_status) {
  if (child_status == Status::Failure) {
    if (!memory_) position_ = 0;
    return done(Status::Failure);
  }

  if (++position_ < children_.size()) return running_child(children_[position_]);

  position_ = 0;
  return done(Status::Success);
}

void SequenceNode::halt() { position_ = 0; }

}  // namespace kodama::builtin
