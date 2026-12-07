#include "builtin/decorator/force_failure_node.hpp"

namespace kodama::builtin {

NodeResult ForceFailureNode::tick() {
  return enter_child();
}

NodeResult ForceFailureNode::next(Status) {
  return done(Status::Failure);
}

}  // namespace kodama::builtin
