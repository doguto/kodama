#include "builtin/decorator/force_failure_node.hpp"

namespace kodama::builtin {

NodeResult ForceFailureNode::tick(Context&) {
  return running_child(child_);
}

NodeResult ForceFailureNode::next(Status) {
  return done(Status::Failure);
}

}  // namespace kodama::builtin
