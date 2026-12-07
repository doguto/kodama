#include "builtin/control/fallback_node.hpp"

namespace kodama::builtin {

NodeResult FallbackNode::tick() {
  if (child_count() == 0) return done(Status::Failure);
  return enter_child(position_);
}

NodeResult FallbackNode::next(const Status child_status) {
  if (child_status == Status::Success) {
    position_ = 0;
    return done(Status::Success);
  }

  if (++position_ < child_count()) return enter_child(position_);

  position_ = 0;
  return done(Status::Failure);
}

void FallbackNode::halt() { position_ = 0; }

}  // namespace kodama::builtin
