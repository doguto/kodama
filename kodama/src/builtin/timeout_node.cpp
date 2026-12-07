#include "builtin/timeout_node.hpp"

namespace kodama::builtin {

TimeoutNode::TimeoutNode(const uint32_t child, const int32_t milliseconds) : child_(child), duration_(milliseconds) {
  need_check = true;
}

NodeResult TimeoutNode::tick(Context& context) {
  if (active_) {
    if (context.now() < deadline_) return stay();
    active_ = false;
    return done(Status::Failure);
  }

  deadline_ = context.now() + duration_;
  if (context.now() >= deadline_) return done(Status::Failure);

  active_ = true;
  return running_child(child_);
}

NodeResult TimeoutNode::next(const Status child_status) {
  active_ = false;
  return done(child_status);
}

void TimeoutNode::halt() {
  active_ = false;
}

}  // namespace kodama::builtin
