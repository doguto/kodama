#include "runtime/node/base/custom_decorator_node.hpp"

namespace kodama::runtime {

CustomDecoratorNode::CustomDecoratorNode(Tree& tree, const uint32_t child, std::unique_ptr<Decorator> decorator)
    : strand_(tree), child_(child), decorator_(std::move(decorator)) {
  used_action = true;
}

NodeResult CustomDecoratorNode::tick(Context& context) {
  if (!running_) {
    decorator_->start(context);
    running_ = true;
  }

  Child child(strand_, child_);
  const Status status = decorator_->tick(context, child);
  if (status == Status::Running) return stay();

  running_ = false;
  strand_.halt();
  return done(status);
}

void CustomDecoratorNode::halt() {
  strand_.halt();
  if (!running_) return;
  running_ = false;
  decorator_->halt();
}

}  // namespace kodama::runtime
