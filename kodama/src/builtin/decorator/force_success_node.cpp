#include "builtin/decorator/force_success_node.hpp"

namespace kodama::builtin {

NodeResult ForceSuccessNode::tick() {
  return enter_child();
}

NodeResult ForceSuccessNode::next(Status) {
  return done(Status::Success);
}

}  // namespace kodama::builtin
