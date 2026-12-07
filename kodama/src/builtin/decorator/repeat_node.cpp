#include "builtin/decorator/repeat_node.hpp"

namespace kodama::builtin {

NodeResult RepeatNode::tick(Context&) {
  count_ = 0;
  return running_child(child_);
}

NodeResult RepeatNode::next(const Status child_status) {
  if (child_status == Status::Failure) return done(Status::Failure);

  ++count_;
  if (limit_ >= 0 && count_ >= limit_) return done(Status::Success);
  return running_child(child_);
}

}  // namespace kodama::builtin
