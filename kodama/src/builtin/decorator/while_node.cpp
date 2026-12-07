#include "builtin/decorator/while_node.hpp"

namespace kodama::builtin {

WhileNode::WhileNode(std::unique_ptr<script::BooleanExpression> condition, const uint32_t child, const int32_t loop_count, const Status otherwise)
    : condition_(std::move(condition)), child_(child), loop_count_(loop_count), otherwise_(otherwise) {
  enable_check();
}

NodeResult WhileNode::tick() {
  if (!condition_->evaluate()) return done(otherwise_);

  count_ = 0;
  return running_child(child_);
}

Status WhileNode::check() { return condition_->evaluate() ? Status::Running : otherwise_; }

NodeResult WhileNode::next(const Status child_status) {
  if (child_status == Status::Failure) return done(Status::Failure);

  ++count_;
  if (loop_count_ >= 0 && count_ >= loop_count_) return done(Status::Success);
  if (!condition_->evaluate()) return done(otherwise_);

  return running_child(child_);
}

}  // namespace kodama::builtin
