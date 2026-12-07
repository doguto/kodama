#include "runtime/node/builtin/sequence_node.hpp"

namespace kodama::runtime {

SequenceNode::SequenceNode(std::vector<uint32_t> children, const Status continue_status, const bool memory)
    : children_(std::move(children)),
      continue_(continue_status),
      stop_(continue_status == Status::Success ? Status::Failure : Status::Success),
      memory_(memory) {}

NodeResult SequenceNode::tick(Context&) {
  if (children_.empty()) return done(continue_);
  return push_child(children_[position_]);
}

NodeResult SequenceNode::next(const Status child_status) {
  if (child_status == stop_) {
    if (!memory_) position_ = 0;
    return done(stop_);
  }

  if (++position_ < children_.size()) return push_child(children_[position_]);

  position_ = 0;
  return done(continue_);
}

void SequenceNode::halt() { position_ = 0; }

}  // namespace kodama::runtime
