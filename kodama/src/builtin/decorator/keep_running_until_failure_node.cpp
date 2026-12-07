#include "builtin/decorator/keep_running_until_failure_node.hpp"

namespace kodama::builtin {

NodeResult KeepRunningUntilFailureNode::tick(Context&) {
  return running_child(child_);
}

NodeResult KeepRunningUntilFailureNode::next(const Status child_status) {
  return child_status == Status::Success ? stay() : done(Status::Failure);
}

}  // namespace kodama::builtin
