#include "builtin/decorator/if_node.hpp"

namespace kodama::builtin {

NodeResult IfNode::tick() {
  return condition_->evaluate() ? enter_child() : done(otherwise_);
}

}  // namespace kodama::builtin
