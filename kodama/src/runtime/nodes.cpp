#include "runtime/nodes.hpp"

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

NodeResult ScriptNode::tick(Context&) {
  for (auto& assignment : assignments_) assignment->execute();
  return done(Status::Success);
}

NodeResult ConstantNode::tick(Context&) { return done(status_); }

NodeResult SequenceNode::tick(Context&) {
  if (children_.empty()) return done(continue_);
  return push_child(children_[position_]);
}

NodeResult SequenceNode::next(const Status child_status) {
  if (child_status == stop_) {
    if (!memory_) position_ = 0;
    return done(stop_);
  }

  if (++position_ < children_.size()) return push_child(children_[position_]);

  position_ = 0;
  return done(continue_);
}

void SequenceNode::halt() { position_ = 0; }

ParallelNode::ParallelNode(
    Tree& tree, const bool wait_for_all, const std::vector<uint32_t>& children, const int32_t success_threshold, const int32_t failure_threshold)
    : wait_for_all_(wait_for_all),
      children_(children),
      results_(children.size(), Status::Idle),
      success_threshold_(success_threshold),
      failure_threshold_(failure_threshold) {
  used_action = true;
  strands_.reserve(children.size());
  for (size_t child_index = 0; child_index < children.size(); child_index++) strands_.emplace_back(tree);
}

NodeResult ParallelNode::tick(Context&) {
  int successes = 0, failures = 0;

  for (size_t child_index = 0; child_index < strands_.size(); child_index++) {
    Status& result = results_[child_index];
    // しきい値で打ち切られて届かなかった子は積まない
    if (result == Status::Idle) strands_[child_index].set_root_node(children_[child_index]);
    if (result == Status::Idle || result == Status::Running) result = strands_[child_index].tick();

    if (result == Status::Success) successes++;
    else if (result == Status::Failure) failures++;

    // 残りの子は tick しない
    if (!wait_for_all_ && (successes >= success_threshold_ || failures >= failure_threshold_)) break;
  }

  Status status;
  if (wait_for_all_) {
    if (successes + failures < success_threshold_) return stay();
    status = failures >= failure_threshold_ ? Status::Failure : Status::Success;
  } else {
    if (successes < success_threshold_ && failures < failure_threshold_) return stay();
    status = successes >= success_threshold_ ? Status::Success : Status::Failure;
  }

  halt();
  return done(status);
}

void ParallelNode::halt() {
  for (size_t child_index = 0; child_index < strands_.size(); child_index++) {
    strands_[child_index].halt();
    results_[child_index] = Status::Idle;
  }
}

NodeResult StatusMapNode::tick(Context&) { return push_child(child_); }

NodeResult StatusMapNode::next(const Status child_status) { return done(child_status == Status::Success ? on_success_ : on_failure_); }

NodeResult RepeatNode::tick(Context&) {
  count_ = 0;
  return push_child(child_);
}

NodeResult RepeatNode::next(const Status child_status) {
  if (child_status == (is_repeat_ ? Status::Failure : Status::Success)) return done(child_status);

  ++count_;
  if (limit_ >= 0 && count_ >= limit_) return done(is_repeat_ ? Status::Success : Status::Failure);
  return push_child(child_);
}

NodeResult KeepRunningUntilFailureNode::tick(Context&) { return push_child(child_); }

NodeResult KeepRunningUntilFailureNode::next(const Status child_status) { return child_status == Status::Success ? stay() : done(child_status); }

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

TimeoutNode::TimeoutNode(const uint32_t child, const int32_t milliseconds) : child_(child), duration_(milliseconds) { need_check = true; }

NodeResult TimeoutNode::tick(Context& context) {
  if (active_) {
    if (context.now() < deadline_) return stay();
    active_ = false;
    return done(Status::Failure);
  }

  deadline_ = context.now() + duration_;
  if (context.now() >= deadline_) return done(Status::Failure);

  active_ = true;
  return push_child(child_);
}

NodeResult TimeoutNode::next(const Status child_status) {
  active_ = false;
  return done(child_status);
}

void TimeoutNode::halt() { active_ = false; }

NodeResult IfNode::tick(Context&) { return condition_->evaluate() ? push_child(child_) : done(otherwise_); }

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

NodeResult IfElseNode::tick(Context&) { return push_child(condition_->evaluate() ? then_child_ : else_child_); }

NodeResult SwitchNode::tick(Context&) {
  for (size_t case_index = 0; case_index < cases_.size(); case_index++) {
    if (cases_[case_index]->evaluate()) return push_child(children_[case_index]);
  }
  return push_child(children_.back());
}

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
