#include "runtime/node/builtin/timeout_node.hpp"

namespace kodama::runtime {

TimeoutNode::TimeoutNode(const uint32_t child, const int32_t milliseconds) : child_(child), duration_(milliseconds) { need_check = true; }

NodeResult TimeoutNode::tick(Context& context) {
  if (active_) {
    if (context.now() < deadline_) return stay();
    active_ = false;
    return done(Status::Failure);
  }

  deadline_ = context.now() + duration_;
  if (context.now() >= deadline_) return done(Status::Failure);

  active_ = true;
  return push_child(child_);
}

NodeResult TimeoutNode::next(const Status child_status) {
  active_ = false;
  return done(child_status);
}

void TimeoutNode::halt() { active_ = false; }

}  // namespace kodama::runtime
