#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/node/context.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/detail/runtime/invalidation.hpp"
#include "kodama/detail/runtime/memo.hpp"
#include "kodama/detail/runtime/state.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/detail/tree/definition.hpp"

namespace kodama {

//  * 新規のサブツリーは単純な再帰 (enter) で評価する。Running で戻った場合は
//    再帰を巻き戻しながら実行中パスを記録する。
//  * 記録したパスは Strand に保持し、次の tick はその先端から再開する。
//  * パス上の Reactive* / Timeout はチェックポイントとして、先端より先に検査する。
//  * Parallel は子ごとに strand を持ち、それらを駆動する。
class Executor : private Child::Operations {
 public:
  Executor(const TreeDefinition& definition, std::vector<std::unique_ptr<Leaf>>& leaves, Invalidation& invalidation, Context& context);
  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  Status tick();
  void halt();

  void set_tracer(Tracer* tracer) { tracer_ = tracer; }
  const NodeState& state() const { return state_; }
  const std::vector<uint32_t>& running_path() const { return strands_[0].path; }

 private:
  // pass-through ノードの要求: 0 child に入る, 1 留まる (Running), 2 status で終了
  struct Action {
    uint8_t type;
    uint32_t child;
    Status status;
  };

  static Action push_action(uint32_t child) { return {0, child, Status::Idle}; }
  static Action yield_action() { return {1, 0, Status::Running}; }
  static Action done_action(Status status) { return {2, 0, status}; }

  enum class Outcome : uint8_t { Running, Done, Execute };

  struct Result {
    Outcome outcome;
    Status status;
  };

  static Status finish(Result result) { return result.outcome == Outcome::Running ? Status::Running : result.status; }

  uint32_t first_child(uint32_t index) const { return index + 1; }
  uint32_t next_sibling(uint32_t child) const { return definition_.nodes[child].end; }
  Kind kind(uint32_t index) const { return definition_.nodes[index].kind; }
  bool is_leaf(uint32_t index) const { return kind(index) == Kind::Leaf; }

  void set(uint32_t index, Status status) {
    if (tracer_ && state_.status[index] != status) tracer_->on_status(index, state_.status[index], status, context_);
    state_.status[index] = status;
  }

  Status enter_leaf(uint32_t leaf_index) {
    Leaf& leaf = *leaves_[leaf_index];
    if (leaf.pure) return memo_.evaluate(leaf_index, leaf, context_);

    leaf.start(context_);
    return leaf.tick(context_);
  }

  // 新規評価。再帰しながら実行中パスを recording_ に記録する
  Status enter(uint32_t index);
  Status enter_body(uint32_t index);
  Status scan_reactive(uint32_t index, uint32_t child);
  Status enter_parallel(uint32_t index);
  Status parallel_result(uint32_t index, int successes, int failures);

  // Parallel はしきい値に達したらその場で決まる（ParallelAll は全部終わるまで決まらない）
  bool parallel_decided(uint32_t index, int successes, int failures) const {
    return kind(index) == Kind::Parallel &&
           (successes >= definition_.parallel_success_threshold[index] ||
            failures >= definition_.parallel_failure_threshold[index]);
  }

  void seal(Strand& strand, size_t base);
  Status start(Strand& strand, uint32_t child);

  // 再開
  Status drive(Strand& strand);
  Result apply(Strand& strand, Action action);
  Status scan_after(Strand& strand, uint32_t checkpoint, uint32_t child);
  Action pass_through_resume(uint32_t index);
  Action pass_through_child_done(uint32_t index, uint32_t child, Status status);
  Status tick_parallel(uint32_t index);
  uint32_t switch_pick(uint32_t index);
  Status tick_decorator(uint32_t index, bool entering);

  Strand& child_strand(uint32_t index) { return strands_[definition_.parallel_strands[index]]; }

  Status child_tick(uint32_t index) override;
  void child_halt(uint32_t index) override;
  bool child_running(uint32_t index) const override { return !strands_[definition_.parallel_strands[index]].path.empty(); }

  uint32_t pop(Strand& strand, Status status);
  void truncate(Strand& strand, size_t length);

  const TreeDefinition& definition_;
  std::vector<std::unique_ptr<Leaf>>& leaves_;
  Invalidation& invalidation_;
  Context& context_;

  NodeState state_;
  LeafMemo memo_;
  std::vector<Strand> strands_;

  // enter() が記録中の strand
  Strand* recording_ = nullptr;

  Tracer* tracer_ = nullptr;
};

}  // namespace kodama
