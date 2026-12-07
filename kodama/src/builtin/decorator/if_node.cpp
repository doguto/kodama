#include "builtin/decorator/if_node.hpp"

namespace kodama::builtin {

NodeResult IfNode::tick(Context&) {
  return condition_->evaluate() ? running_child(child_) : done(otherwise_);
}

}  // namespace kodama::builtin
