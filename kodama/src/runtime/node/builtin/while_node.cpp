#include "runtime/node/builtin/while_node.hpp"

namespace kodama::runtime {

WhileNode::WhileNode(std::unique_ptr<script::BooleanExpression> condition, const uint32_t child, const Status otherwise)
    : condition_(std::move(condition)), child_(child), otherwise_(otherwise) {
  need_check = true;
}

NodeResult WhileNode::tick(Context&) {
  const bool holds = condition_->evaluate();

  if (active_) {
    if (holds) return stay();
    active_ = false;
    return done(otherwise_);
  }

  if (!holds) return done(otherwise_);

  active_ = true;
  return push_child(child_);
}

NodeResult WhileNode::next(const Status child_status) {
  active_ = false;
  return done(child_status);
}

void WhileNode::halt() { active_ = false; }

}  // namespace kodama::runtime
