#include "runtime/node/builtin/repeat_node.hpp"

namespace kodama::runtime {

NodeResult RepeatNode::tick(Context&) {
  count_ = 0;
  return push_child(child_);
}

NodeResult RepeatNode::next(const Status child_status) {
  if (child_status == (is_repeat_ ? Status::Failure : Status::Success)) return done(child_status);

  ++count_;
  if (limit_ >= 0 && count_ >= limit_) return done(is_repeat_ ? Status::Success : Status::Failure);
  return push_child(child_);
}

}  // namespace kodama::runtime
