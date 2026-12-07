#include "builtin/decorator/retry_node.hpp"

namespace kodama::builtin {

NodeResult RetryNode::tick(Context&) {
  count_ = 0;
  return running_child(child_);
}

NodeResult RetryNode::next(const Status child_status) {
  if (child_status == Status::Success) return done(Status::Success);

  ++count_;
  if (limit_ >= 0 && count_ >= limit_) return done(Status::Failure);
  return running_child(child_);
}

}  // namespace kodama::builtin
