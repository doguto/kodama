#include "builtin/control/sequence_node.hpp"

namespace kodama::builtin {

NodeResult SequenceNode::tick() {
  if (child_count() == 0) return done(Status::Success);
  return enter_child(position_);
}

NodeResult SequenceNode::next(const Status child_status) {
  if (child_status == Status::Failure) {
    if (!memory_) position_ = 0;
    return done(Status::Failure);
  }

  if (++position_ < child_count()) return enter_child(position_);

  position_ = 0;
  return done(Status::Success);
}

void SequenceNode::halt() { position_ = 0; }

}  // namespace kodama::builtin
