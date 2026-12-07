#include "builtin/control/if_else_node.hpp"

namespace kodama::builtin {

NodeResult IfElseNode::tick() {
  return enter_child(condition_->evaluate() ? 0 : 1);
}

}  // namespace kodama::builtin
