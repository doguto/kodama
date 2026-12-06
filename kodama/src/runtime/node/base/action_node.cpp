#include "runtime/node/base/action_node.hpp"

namespace kodama::runtime {

ActionNode::ActionNode(std::unique_ptr<Action> action) : action_(std::move(action)) { used_action = true; }

NodeResult ActionNode::tick(Context& context) {
  if (!running_) {
    action_->start(context);
    running_ = true;
  }

  const Status status = action_->tick(context);
  if (status == Status::Running) return stay();

  running_ = false;
  return done(status);
}

void ActionNode::halt() {
  if (!running_) return;
  running_ = false;
  action_->halt();
}

}  // namespace kodama::runtime
