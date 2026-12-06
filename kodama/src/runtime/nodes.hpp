#pragma once
#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/detail/runtime/strand.hpp"
#include "kodama/detail/tree/kind.hpp"
#include "kodama/node/action.hpp"
#include "kodama/node/decorator.hpp"
#include "runtime/node.hpp"
#include "script/compiler.hpp"

// 種類ごとのノード。Generator が平坦化した木から作る
namespace kodama::runtime {

class ActionNode final : public Node {
 public:
  explicit ActionNode(std::unique_ptr<Action> action) : action_(std::move(action)) { uses_action = true; }

  NodeResult tick(Context& context) override;
  void halt() override;

 private:
  std::unique_ptr<Action> action_;
  bool running_ = false;
};

// Script。黒板のほかに作用しないので Action に数えない
class ScriptNode final : public Node {
 public:
  explicit ScriptNode(std::vector<std::unique_ptr<script::Assignment>> assignments) : assignments_(std::move(assignments)) {}

  NodeResult tick(Context&) override;

 private:
  std::vector<std::unique_ptr<script::Assignment>> assignments_;
};

class ConstantNode final : public Node {
 public:
  explicit ConstantNode(Status status) : status_(status) {}

  NodeResult tick(Context&) override;

 private:
  Status status_;
};

// Sequence / SequenceWithMemory / Fallback
class SequenceNode final : public Node {
 public:
  SequenceNode(Kind kind, std::vector<uint32_t> children)
      : children_(std::move(children)), continue_(continue_status_of(kind)), stop_(stop_of(kind)), memory_(kind == Kind::SequenceWithMemory) {}

  // SequenceWithMemory は失敗した子から入り直す
  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;
  void halt() override;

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
  ParallelNode(Tree& tree, bool wait_for_all, const std::vector<uint32_t>& children, int32_t success_threshold, int32_t failure_threshold);

  NodeResult tick(Context&) override;
  void halt() override;

 private:
  bool wait_for_all_;
  std::vector<Strand> strands_;
  std::vector<Status> results_;
  int32_t success_threshold_;
  int32_t failure_threshold_;
};

// Inverter / ForceSuccess / ForceFailure
class StatusMapNode final : public Node {
 public:
  StatusMapNode(uint32_t child, Status on_success, Status on_failure) : child_(child), on_success_(on_success), on_failure_(on_failure) {}

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
  Status on_success_;
  Status on_failure_;
};

// Repeat は Success の間、Retry は Failure の間、子に入り直す
class RepeatNode final : public Node {
 public:
  RepeatNode(uint32_t child, bool is_repeat, int32_t limit) : child_(child), is_repeat_(is_repeat), limit_(limit) {}

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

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

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
};

// 期限まで先端で待ってから子に入る
class DelayNode final : public Node {
 public:
  DelayNode(uint32_t child, int32_t milliseconds) : child_(child), duration_(milliseconds) {}

  NodeResult tick(Context& context) override;
  void halt() override;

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

  NodeResult tick(Context& context) override;
  NodeResult next(Status child_status) override;
  void halt() override;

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

  NodeResult tick(Context&) override;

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

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;
  void halt() override;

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

  NodeResult tick(Context&) override;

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

  NodeResult tick(Context&) override;

 private:
  std::vector<std::unique_ptr<script::BooleanExpression>> cases_;
  std::vector<uint32_t> children_;
};

// 子は自分の strand で、デコレータが Child::tick() を呼んだときに進む
class CustomDecoratorNode final : public Node {
 public:
  CustomDecoratorNode(Tree& tree, uint32_t child, std::unique_ptr<Decorator> decorator) : strand_(tree, child), decorator_(std::move(decorator)) {
    uses_action = true;
  }

  NodeResult tick(Context& context) override;
  void halt() override;

 private:
  Strand strand_;
  std::unique_ptr<Decorator> decorator_;
  bool running_ = false;
};

}  // namespace kodama::runtime
