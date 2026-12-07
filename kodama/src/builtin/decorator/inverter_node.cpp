#include "builtin/decorator/inverter_node.hpp"

namespace kodama::builtin {

NodeResult InverterNode::tick(Context&) {
  return running_child(child_);
}

NodeResult InverterNode::next(const Status child_status) {
  return done(child_status == Status::Success ? Status::Failure : Status::Success);
}

}  // namespace kodama::builtin
