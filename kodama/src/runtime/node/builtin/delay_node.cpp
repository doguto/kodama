#include "runtime/node/builtin/delay_node.hpp"

namespace kodama::runtime {

NodeResult DelayNode::tick(Context& context) {
  if (!waiting_) {
    deadline_ = context.now() + duration_;
    waiting_ = true;
  }

  if (context.now() < deadline_) return stay();

  waiting_ = false;
  return push_child(child_);
}

void DelayNode::halt() { waiting_ = false; }

}  // namespace kodama::runtime
