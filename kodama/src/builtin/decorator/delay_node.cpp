#include "builtin/decorator/delay_node.hpp"

namespace kodama::builtin {

NodeResult DelayNode::tick() {
  if (!waiting_) {
    deadline_ = context().now() + duration_;
    waiting_ = true;
  }

  if (context().now() < deadline_) return stay();

  waiting_ = false;
  return enter_child();
}

void DelayNode::halt() { waiting_ = false; }

}  // namespace kodama::builtin
