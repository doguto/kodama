#pragma once
#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/detail/runtime/executor.hpp"
#include "kodama/node/action.hpp"
#include "kodama/node/decorator.hpp"
#include "runtime/node.hpp"
#include "script/compiler.hpp"

// 種類ごとのノード。Generator が平坦化した木から作る
namespace kodama::runtime {

class ActionNode final : public Node {
 public:
  explicit ActionNode(std::unique_ptr<Action> action) : action_(std::move(action)) { uses_action = true; }

  NodeResult tick(Context& context) override {
    if (!running_) {
      action_->start(context);
      running_ = true;
    }

    const Status status = action_->tick(context);
    if (status == Status::Running) return stay();

    running_ = false;
    return done(status);
  }

  void halt() override {
    if (!running_) return;
    running_ = false;
    action_->halt();
  }

 private:
  std::unique_ptr<Action> action_;
  bool running_ = false;
};

// Script。黒板のほかに作用しないので Action に数えない
class ScriptNode final : public Node {
 public:
  explicit ScriptNode(std::vector<std::unique_ptr<script::Assignment>> assignments) : assignments_(std::move(assignments)) {}

  NodeResult tick(Context&) override {
    for (auto& assignment : assignments_) assignment->execute();
    return done(Status::Success);
  }

 private:
  std::vector<std::unique_ptr<script::Assignment>> assignments_;
};

class ConstantNode final : public Node {
 public:
  explicit ConstantNode(Status status) : status_(status) {}

  NodeResult tick(Context&) override { return done(status_); }

 private:
  Status status_;
};

// Sequence / SequenceWithMemory / Fallback
class SequenceNode final : public Node {
 public:
  SequenceNode(Kind kind, std::vector<uint32_t> children)
      : children_(std::move(children)), continue_(continue_status_of(kind)), stop_(stop_of(kind)), memory_(kind == Kind::SequenceWithMemory) {}

  // SequenceWithMemory は失敗した子から入り直す
  NodeResult tick(Context&) override {
    if (children_.empty()) return done(continue_);
    return push_child(children_[position_]);
  }

  NodeResult next(Status child_status) override {
    if (child_status == stop_) {
      if (!memory_) position_ = 0;
      return done(stop_);
    }

    if (++position_ < children_.size()) return push_child(children_[position_]);

    position_ = 0;
    return done(continue_);
  }

  void halt() override { position_ = 0; }

 private:
  std::vector<uint32_t> children_;
  size_t position_ = 0;
  Status continue_;
  Status stop_;
  bool memory_;
};

// Parallel / ParallelAll。子ごとに strand を持ち、tick ごとにまだ終わっていない子を回す
class ParallelNode final : public Node {
 public:
  ParallelNode(Executor& executor, uint32_t index, bool wait_for_all, std::vector<uint32_t> children, int32_t success_threshold,
               int32_t failure_threshold)
      : executor_(executor),
        index_(index),
        wait_for_all_(wait_for_all),
        children_(std::move(children)),
        results_(children_.size(), Status::Idle),
        success_threshold_(success_threshold),
        failure_threshold_(failure_threshold) {
    uses_action = true;
  }

  NodeResult tick(Context&) override {
    int successes = 0, failures = 0;

    for (uint32_t child_index = 0; child_index < children_.size(); child_index++) {
      Status& result = results_[child_index];
      if (result == Status::Idle || result == Status::Running) result = executor_.run(executor_.child_strand(index_, child_index), children_[child_index]);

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

  void halt() override {
    for (uint32_t child_index = 0; child_index < children_.size(); child_index++) {
      executor_.truncate(executor_.child_strand(index_, child_index), 0);
      results_[child_index] = Status::Idle;
    }
  }

 private:
  Executor& executor_;
  uint32_t index_;
  bool wait_for_all_;
  std::vector<uint32_t> children_;
  std::vector<Status> results_;
  int32_t success_threshold_;
  int32_t failure_threshold_;
};

// Inverter / ForceSuccess / ForceFailure
class StatusMapNode final : public Node {
 public:
  StatusMapNode(uint32_t child, Status on_success, Status on_failure) : child_(child), on_success_(on_success), on_failure_(on_failure) {}

  NodeResult tick(Context&) override { return push_child(child_); }
  NodeResult next(Status child_status) override { return done(child_status == Status::Success ? on_success_ : on_failure_); }

 private:
  uint32_t child_;
  Status on_success_;
  Status on_failure_;
};

// Repeat は Success の間、Retry は Failure の間、子に入り直す
class RepeatNode final : public Node {
 public:
  RepeatNode(uint32_t child, bool is_repeat, int32_t limit) : child_(child), is_repeat_(is_repeat), limit_(limit) {}

  NodeResult tick(Context&) override {
    count_ = 0;
    return push_child(child_);
  }

  NodeResult next(Status child_status) override {
    if (child_status == (is_repeat_ ? Status::Failure : Status::Success)) return done(child_status);

    ++count_;
    if (limit_ >= 0 && count_ >= limit_) return done(is_repeat_ ? Status::Success : Status::Failure);
    return push_child(child_);
  }

 private:
  uint32_t child_;
  bool is_repeat_;
  int32_t limit_;
  int64_t count_ = 0;
};

// 子が Success なら先端に留まり、次の tick で子に入り直す
class KeepRunningUntilFailureNode final : public Node {
 public:
  explicit KeepRunningUntilFailureNode(uint32_t child) : child_(child) {}

  NodeResult tick(Context&) override { return push_child(child_); }
  NodeResult next(Status child_status) override { return child_status == Status::Success ? stay() : done(child_status); }

 private:
  uint32_t child_;
};

// 期限まで先端で待ってから子に入る
class DelayNode final : public Node {
 public:
  DelayNode(uint32_t child, int32_t milliseconds) : child_(child), duration_(milliseconds) {}

  NodeResult tick(Context& context) override {
    if (!waiting_) {
      deadline_ = context.now() + duration_;
      waiting_ = true;
    }

    if (context.now() < deadline_) return stay();

    waiting_ = false;
    return push_child(child_);
  }

  void halt() override { waiting_ = false; }

 private:
  uint32_t child_;
  std::chrono::milliseconds duration_;
  Clock::time_point deadline_{};
  bool waiting_ = false;
};

// 期限を過ぎたら子を halt して Failure
class TimeoutNode final : public Node {
 public:
  TimeoutNode(uint32_t child, int32_t milliseconds) : child_(child), duration_(milliseconds) { need_check = true; }

  NodeResult tick(Context& context) override {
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

  NodeResult next(Status child_status) override {
    active_ = false;
    return done(child_status);
  }

  void halt() override { active_ = false; }

 private:
  uint32_t child_;
  std::chrono::milliseconds duration_;
  Clock::time_point deadline_{};
  bool active_ = false;
};

class IfNode final : public Node {
 public:
  IfNode(std::unique_ptr<script::BooleanExpression> condition, uint32_t child, Status otherwise)
      : condition_(std::move(condition)), child_(child), otherwise_(otherwise) {}

  NodeResult tick(Context&) override { return condition_->evaluate() ? push_child(child_) : done(otherwise_); }

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t child_;
  Status otherwise_;
};

// 子が Running の間も毎 tick 条件を評価し、偽になったら子を halt して otherwise を返す
class WhileNode final : public Node {
 public:
  WhileNode(std::unique_ptr<script::BooleanExpression> condition, uint32_t child, Status otherwise)
      : condition_(std::move(condition)), child_(child), otherwise_(otherwise) {
    need_check = true;
  }

  NodeResult tick(Context&) override {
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

  NodeResult next(Status child_status) override {
    active_ = false;
    return done(child_status);
  }

  void halt() override { active_ = false; }

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t child_;
  Status otherwise_;
  bool active_ = false;
};

class IfElseNode final : public Node {
 public:
  IfElseNode(std::unique_ptr<script::BooleanExpression> condition, uint32_t then_child, uint32_t else_child)
      : condition_(std::move(condition)), then_child_(then_child), else_child_(else_child) {}

  NodeResult tick(Context&) override { return push_child(condition_->evaluate() ? then_child_ : else_child_); }

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t then_child_;
  uint32_t else_child_;
};

// 最初に成り立った case の子、なければ最後の default に入る
class SwitchNode final : public Node {
 public:
  SwitchNode(std::vector<std::unique_ptr<script::BooleanExpression>> cases, std::vector<uint32_t> children)
      : cases_(std::move(cases)), children_(std::move(children)) {}

  NodeResult tick(Context&) override {
    for (size_t case_index = 0; case_index < cases_.size(); case_index++) {
      if (cases_[case_index]->evaluate()) return push_child(children_[case_index]);
    }
    return push_child(children_.back());
  }

 private:
  std::vector<std::unique_ptr<script::BooleanExpression>> cases_;
  std::vector<uint32_t> children_;
};

// 子は自分の strand で、デコレータが Child::tick() を呼んだときに進む
class CustomDecoratorNode final : public Node {
 public:
  CustomDecoratorNode(Executor& executor, uint32_t index, std::unique_ptr<Decorator> decorator)
      : executor_(executor), index_(index), decorator_(std::move(decorator)) {
    uses_action = true;
  }

  NodeResult tick(Context& context) override {
    if (!running_) {
      decorator_->start(context);
      running_ = true;
    }

    Child child(executor_.child_operations(), index_);
    const Status status = decorator_->tick(context, child);
    if (status == Status::Running) return stay();

    running_ = false;
    executor_.truncate(executor_.child_strand(index_, 0), 0);
    return done(status);
  }

  void halt() override {
    executor_.truncate(executor_.child_strand(index_, 0), 0);
    if (!running_) return;
    running_ = false;
    decorator_->halt();
  }

 private:
  Executor& executor_;
  uint32_t index_;
  std::unique_ptr<Decorator> decorator_;
  bool running_ = false;
};

}  // namespace kodama::runtime
