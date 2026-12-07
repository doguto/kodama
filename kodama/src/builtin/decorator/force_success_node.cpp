#include "builtin/decorator/force_success_node.hpp"

namespace kodama::builtin {

NodeResult ForceSuccessNode::tick(Context&) {
  return running_child(child_);
}

NodeResult ForceSuccessNode::next(Status) {
  return done(Status::Success);
}

}  // namespace kodama::builtin
