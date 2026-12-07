#include "builtin/decorator/timeout_node.hpp"

namespace kodama::builtin {

TimeoutNode::TimeoutNode(const uint32_t child, const int32_t milliseconds) : child_(child), duration_(milliseconds) {}

NodeResult TimeoutNode::tick(Context& context) {
  deadline_ = context.now() + duration_;
  if (context.now() >= deadline_) return done(Status::Failure);
  return running_child(child_);
}

Status TimeoutNode::check(Context& context) { return context.now() < deadline_ ? Status::Running : Status::Failure; }

NodeResult TimeoutNode::next(const Status child_status) { return done(child_status); }

}  // namespace kodama::builtin
