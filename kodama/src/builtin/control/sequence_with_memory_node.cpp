#include "builtin/control/sequence_with_memory_node.hpp"

namespace kodama::builtin {

NodeResult SequenceWithMemoryNode::tick() {
  if (child_count() == 0) return done(Status::Success);
  return enter_child(position_);
}

NodeResult SequenceWithMemoryNode::next(const Status child_status) {
  if (child_status == Status::Failure) return done(Status::Failure);

  if (++position_ < child_count()) return enter_child(position_);

  position_ = 0;
  return done(Status::Success);
}

void SequenceWithMemoryNode::halt() { position_ = 0; }

}  // namespace kodama::builtin
