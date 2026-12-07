#include "builtin/control/if_else_node.hpp"

namespace kodama::builtin {

NodeResult IfElseNode::tick(Context&) {
  return running_child(condition_->evaluate() ? then_child_ : else_child_);
}

}  // namespace kodama::builtin
