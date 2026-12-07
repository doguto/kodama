#include "builtin/while_node.hpp"

namespace kodama::builtin {

WhileNode::WhileNode(std::unique_ptr<script::BooleanExpression> condition, const uint32_t child, const int32_t loop_count, const Status otherwise)
    : condition_(std::move(condition)), child_(child), loop_count_(loop_count), otherwise_(otherwise) {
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
  count_ = 0;
  return running_child(child_);
}

NodeResult WhileNode::next(const Status child_status) {
  if (child_status == Status::Failure) {
    active_ = false;
    return done(Status::Failure);
  }

  ++count_;
  if (loop_count_ >= 0 && count_ >= loop_count_) {
    active_ = false;
    return done(Status::Success);
  }

  if (!condition_->evaluate()) {
    active_ = false;
    return done(otherwise_);
  }

  return running_child(child_);
}

void WhileNode::halt() { active_ = false; }

}  // namespace kodama::builtin
