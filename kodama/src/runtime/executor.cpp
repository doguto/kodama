#include "kodama/runtime/executor.hpp"

#include <algorithm>
#include <chrono>

namespace kodama {

Executor::Executor(const TreeDefinition& definition, std::vector<std::unique_ptr<Leaf>>& leaves, Invalidation& invalidation, Context& context)
    : definition_(definition), leaves_(leaves), invalidation_(invalidation), context_(context) {
  state_.reset(definition.size());
  memo_.initialize(leaves);
  // 容量を根からリーフまでの最長チェーンにしておき、tick 中の確保をなくす
  strands_.assign(definition.strand_count, {});
  for (auto& strand : strands_) {
    strand.path.reserve(definition.max_depth);
    strand.checkpoints.reserve(definition.max_depth);
  }
}

Status Executor::tick() {
  Strand& root = strands_[0];
  return root.path.empty() ? start(root, 0) : drive(root);
}

void Executor::halt() { truncate(strands_[0], 0); }

// ---------------------------------------------------------------- 新規評価
// ノード index を最初から再帰的に評価する。Running で終わった場合は、記録中の
// strand (recording_) に index を追加する（リーフが先に入る）。
Status Executor::enter(uint32_t index) {
  const size_t mark = recording_->path.size();
  Status status = enter_body(index);
  set(index, status);
  if (status == Status::Running) recording_->path.push_back(index);
  else recording_->path.resize(mark);
  return status;
}
Status Executor::enter_body(uint32_t index) {
  const Node& node = definition_.nodes[index];
  switch (node.kind) {
    case Kind::Leaf: return enter_leaf(node.leaf);
    case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
      const Status continue_status = continue_status_of(node.kind), stop = stop_of(node.kind);
      uint32_t child = state_.cursor[index] ? state_.cursor[index] : first_child(index);  // SequenceWithMemory は失敗した子から再開する
      for (; child < node.end; child = next_sibling(child)) {
        Status status = enter(child);
        if (status == Status::Running) { state_.cursor[index] = child; return status; }
        if (status == stop) { state_.cursor[index] = node.kind == Kind::SequenceWithMemory ? child : 0; return status; }
      }
      state_.cursor[index] = 0;
      return continue_status;
    }
    case Kind::ReactiveSequence: case Kind::ReactiveFallback: {
      state_.cursor[index] = 0;
      invalidation_.dirty(index) = 0;
      return scan_reactive(index, first_child(index));
    }
    case Kind::Parallel: case Kind::ParallelAll: return enter_parallel(index);
    case Kind::Switch: {
      const uint32_t child = switch_pick(index);
      state_.cursor[index] = child;
      return enter(child);
    }
    case Kind::Decorator: child_strand(index).clear(); return tick_decorator(index, true);
    case Kind::Inverter: {
      Status status = enter(first_child(index));
      if (status == Status::Success) return Status::Failure;
      if (status == Status::Failure) return Status::Success;
      return status;
    }
    case Kind::ForceSuccess: { Status status = enter(first_child(index)); return status == Status::Running ? status : Status::Success; }
    case Kind::ForceFailure: { Status status = enter(first_child(index)); return status == Status::Running ? status : Status::Failure; }
    case Kind::KeepRunningUntilFailure: {
      Status status = enter(first_child(index));
      return status == Status::Success ? Status::Running : status;  // 先端に留まり、次の tick で子に入り直す
    }
    case Kind::Repeat: case Kind::Retry: {
      const bool is_repeat = node.kind == Kind::Repeat;
      state_.loop_count[index] = 0;
      for (;;) {
        Status status = enter(first_child(index));
        if (status == Status::Running) return status;
        if (is_repeat ? status == Status::Failure : status == Status::Success) return status;
        ++state_.loop_count[index];
        if (node.parameter >= 0 && state_.loop_count[index] >= node.parameter) return is_repeat ? Status::Success : Status::Failure;
      }
    }
    case Kind::Timeout: {
      state_.deadline[index] = context_.now() + std::chrono::milliseconds(node.parameter);
      if (context_.now() >= state_.deadline[index]) return Status::Failure;  // milliseconds <= 0 のとき
      return enter(first_child(index));
    }
    case Kind::Precondition:
      if (enter_leaf(node.leaf) != Status::Success) return static_cast<Status>(node.second_parameter);
      return enter(first_child(index));
    case Kind::Delay: {
      state_.deadline[index] = context_.now() + std::chrono::milliseconds(node.parameter);
      state_.delay_done[index] = 0;
      if (context_.now() < state_.deadline[index]) return Status::Running;  // strand の先端で待機する
      state_.delay_done[index] = 1;
      return enter(first_child(index));
    }
  }
  throw Error("bad node kind");
}
// reactive index の child 以降の子をそれぞれ新規に評価する
Status Executor::scan_reactive(uint32_t index, uint32_t child) {
  const Status stop = stop_of(definition_.nodes[index].kind);
  for (; child < definition_.nodes[index].end; child = next_sibling(child)) {
    Status status = enter(child);
    if (status == Status::Running) { state_.cursor[index] = child; return status; }
    if (status == stop) return status;
  }
  return continue_status_of(definition_.nodes[index].kind);
}
Status Executor::enter_parallel(uint32_t index) {
  const Node& node = definition_.nodes[index];
  int successes = 0, failures = 0;
  uint32_t child_index = 0;
  for (uint32_t child = first_child(index); child < node.end; child = next_sibling(child), child_index++) {
    Strand& strand = strands_[definition_.parallel_strands[index] + child_index];
    strand.clear();
    Strand* save = recording_;
    recording_ = &strand;
    Status status = enter(child);
    recording_ = save;
    if (status == Status::Running) {
      seal(strand, 0);
      state_.parallel_done[child] = 0;
    } else {
      state_.parallel_done[child] = status == Status::Success ? 1 : 2;
      (status == Status::Success ? successes : failures)++;
      if (parallel_decided(index, successes, failures)) break;  // 残りの子は tick しない
    }
  }
  return parallel_result(index, successes, failures);
}
Status Executor::parallel_result(uint32_t index, int successes, int failures) {
  if (kind(index) == Kind::ParallelAll) {
    if (successes + failures < definition_.parallel_success_threshold[index]) return Status::Running;
    return failures >= definition_.parallel_failure_threshold[index] ? Status::Failure : Status::Success;
  }
  if (successes >= definition_.parallel_success_threshold[index] || failures >= definition_.parallel_failure_threshold[index]) {
    uint32_t child_index = 0;
    for (uint32_t child = first_child(index); child < definition_.nodes[index].end; child = next_sibling(child), child_index++) truncate(strands_[definition_.parallel_strands[index] + child_index], 0);
    return successes >= definition_.parallel_success_threshold[index] ? Status::Success : Status::Failure;
  }
  return Status::Running;
}

// 記録したパスはリーフが先頭なので反転し、チェックポイントを登録する
void Executor::seal(Strand& strand, size_t base) {
  std::reverse(strand.path.begin() + (long)base, strand.path.end());
  for (size_t position = base; position < strand.path.size(); position++)
    if (is_checkpoint(kind(strand.path[position]))) strand.checkpoints.push_back((uint32_t)position);
}
// child を新規に評価し、その実行中パスを strand の上に積む
Status Executor::start(Strand& strand, uint32_t child) {
  const size_t base = strand.path.size();
  Strand* save = recording_;
  recording_ = &strand;
  Status status = enter(child);
  recording_ = save;
  if (status == Status::Running) seal(strand, base);
  return status;
}

// ---------------------------------------------------------------- 再開
Status Executor::drive(Strand& strand) {
  // 1. チェックポイントを根側から検査する
  for (size_t checkpoint_index = 0; checkpoint_index < strand.checkpoints.size(); checkpoint_index++) {
    const uint32_t position = strand.checkpoints[checkpoint_index];
    const uint32_t checkpoint = strand.path[position];
    if (definition_.nodes[checkpoint].kind == Kind::Switch) {  // 選ぶ子が変わったら、実行中の子を止めて切り替える
      const uint32_t child = switch_pick(checkpoint);
      if (child == state_.cursor[checkpoint]) continue;
      truncate(strand, position + 1);
      state_.cursor[checkpoint] = child;
      Status status = start(strand, child);
      if (status == Status::Running) return status;
      return finish(apply(strand, done_action(status)));
    }
    if (definition_.nodes[checkpoint].kind == Kind::Timeout) {
      if (context_.now() >= state_.deadline[checkpoint]) {  // 期限切れ: 子は再 tick しない
        truncate(strand, position + 1);
        return finish(apply(strand, done_action(Status::Failure)));
      }
      continue;
    }
    // reactive: 実行中の子より前の子を再検査する
    const Status stop = stop_of(definition_.nodes[checkpoint].kind);
    uint32_t child = first_child(checkpoint);
    if (!invalidation_.dirty(checkpoint) && state_.cursor[checkpoint] >= invalidation_.prefix_end(checkpoint)) child = invalidation_.prefix_end(checkpoint);  // ガードに変化なし
    invalidation_.dirty(checkpoint) = 0;
    for (; child < state_.cursor[checkpoint]; child = next_sibling(child)) {
      Status status;
      if (is_leaf(child)) {  // ガードの場合が大半で、記録は不要
        status = enter_leaf(definition_.nodes[child].leaf);
        set(child, status);
        if (status == Status::Running) {  // 前の子が実行権を奪ったので古いパスを捨てる
          truncate(strand, position + 1);
          strand.path.push_back(child);
          state_.cursor[checkpoint] = child;
          return status;
        }
      } else {
        Strand& scratch = strands_[definition_.reactive_scratch[checkpoint]];
        scratch.clear();
        status = start(scratch, child);
        if (status == Status::Running) {  // 前の子が実行権を奪ったので古いパスを捨てる
          truncate(strand, position + 1);
          const uint32_t base = (uint32_t)strand.path.size();
          strand.path.insert(strand.path.end(), scratch.path.begin(), scratch.path.end());
          for (uint32_t checkpoint_position : scratch.checkpoints) strand.checkpoints.push_back(checkpoint_position + base);
          scratch.clear();
          state_.cursor[checkpoint] = child;
          return status;
        }
      }
      if (status == stop) {
        truncate(strand, position + 1);
        state_.cursor[checkpoint] = 0;
        return finish(apply(strand, done_action(stop)));
      }
    }
  }
  // 2. 先端を tick し、結果を根側へ伝播する
  for (;;) {
    const uint32_t tip = strand.path.back();
    Result result;
    if (is_pass_through(kind(tip))) {
      result = apply(strand, pass_through_resume(tip));
    } else {
      Status status = is_leaf(tip) ? leaves_[definition_.nodes[tip].leaf]->tick(context_) : kind(tip) == Kind::Decorator ? tick_decorator(tip, false) : tick_parallel(tip);
      if (status == Status::Running) return status;
      result = apply(strand, done_action(status));
    }
    if (result.outcome != Outcome::Execute) return finish(result);
  }
}


// strand の先端にアクションを適用する。done_action は先端を pop して結果を下のノードへ渡し、
// 実行中のノードが現れるまで繰り返す。
Executor::Result Executor::apply(Strand& strand, Action action) {
  for (;;) {
    uint32_t child;
    Status status;
    if (action.type == 0) {
      child = action.child;
      status = start(strand, child);
      if (status == Status::Running) return { Outcome::Running, status };
      if (strand.path.empty()) return { Outcome::Done, status };
    } else if (action.type == 1) {
      return { Outcome::Running, Status::Running };
    } else {
      child = pop(strand, action.status);
      status = action.status;
      if (strand.path.empty()) return { Outcome::Done, status };
    }
    const uint32_t parent = strand.path.back();
    if (is_pass_through(kind(parent))) {
      action = pass_through_child_done(parent, child, status);
    } else if (definition_.nodes[parent].kind == Kind::Timeout) {
      action = done_action(status);
    } else {  // reactive: 実行中の子が終了したので、続く子を評価する
      state_.cursor[parent] = 0;
      if (status == stop_of(definition_.nodes[parent].kind)) { action = done_action(status); continue; }
      Status scan_status = scan_after(strand, parent, next_sibling(child));
      if (scan_status == Status::Running) return { Outcome::Running, scan_status };
      action = done_action(scan_status);
    }
  }
}
Status Executor::scan_after(Strand& strand, uint32_t checkpoint, uint32_t child) {
  const Status stop = stop_of(definition_.nodes[checkpoint].kind);
  for (; child < definition_.nodes[checkpoint].end; child = next_sibling(child)) {
    Status status = start(strand, child);
    if (status == Status::Running) { state_.cursor[checkpoint] = child; return status; }
    if (status == stop) return status;
  }
  return continue_status_of(definition_.nodes[checkpoint].kind);
}

// pass-through ノード index が strand の先端にある（Delay の待機中 / KeepRunning）
Executor::Action Executor::pass_through_resume(uint32_t index) {
  if (definition_.nodes[index].kind == Kind::Delay) {
    if (context_.now() < state_.deadline[index]) return yield_action();
    state_.delay_done[index] = 1;
  }
  return push_action(first_child(index));
}
// pass-through ノード index の子 child が status で終了した
Executor::Action Executor::pass_through_child_done(uint32_t index, uint32_t child, Status status) {
  const Node& node = definition_.nodes[index];
  switch (node.kind) {
    case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
      const Status continue_status = continue_status_of(node.kind), stop = stop_of(node.kind);
      if (status == stop) {
        state_.cursor[index] = node.kind == Kind::SequenceWithMemory ? child : 0;
        return done_action(stop);
      }
      const uint32_t next = next_sibling(child);
      if (next < node.end) { state_.cursor[index] = next; return push_action(next); }
      state_.cursor[index] = 0;
      return done_action(continue_status);
    }
    case Kind::Inverter: return done_action(status == Status::Success ? Status::Failure : Status::Success);
    case Kind::ForceSuccess: return done_action(Status::Success);
    case Kind::ForceFailure: return done_action(Status::Failure);
    case Kind::KeepRunningUntilFailure: return status == Status::Success ? yield_action() : done_action(status);
    case Kind::Repeat: case Kind::Retry: {
      const bool is_repeat = node.kind == Kind::Repeat;
      if (is_repeat ? status == Status::Failure : status == Status::Success) return done_action(status);
      ++state_.loop_count[index];
      if (node.parameter >= 0 && state_.loop_count[index] >= node.parameter) return done_action(is_repeat ? Status::Success : Status::Failure);
      return push_action(child);
    }
    default: return done_action(status);  // Delay
  }
}

Status Executor::tick_parallel(uint32_t index) {
  const Node& node = definition_.nodes[index];
  int successes = 0, failures = 0;
  uint32_t child_index = 0;
  for (uint32_t child = first_child(index); child < node.end; child = next_sibling(child), child_index++) {
    uint8_t done = state_.parallel_done[child];
    if (!done) {
      Strand& strand = strands_[definition_.parallel_strands[index] + child_index];
      Status status = strand.path.empty() ? start(strand, child) : drive(strand);
      if (status != Status::Running) done = state_.parallel_done[child] = status == Status::Success ? 1 : 2;
    }
    if (done == 1) successes++;
    else if (done == 2) failures++;
    if (parallel_decided(index, successes, failures)) break;
  }
  return parallel_result(index, successes, failures);
}

// case の条件を順に評価し、最初に成り立った子（なければ最後の default）を返す
uint32_t Executor::switch_pick(uint32_t index) {
  const Node& node = definition_.nodes[index];
  uint32_t child = first_child(index);
  for (int32_t case_index = 0; case_index < node.parameter; case_index++, child = next_sibling(child))
    if (enter_leaf(node.leaf + (uint32_t)case_index) == Status::Success) return child;
  return child;
}

Status Executor::tick_decorator(uint32_t index, bool entering) {
  Child child(this, index);
  Decorator& decorator = static_cast<Decorator&>(*leaves_[definition_.nodes[index].leaf]);
  if (entering) decorator.start(context_);
  Status status = decorator.tick(context_, child);
  if (status != Status::Running && !child_strand(index).path.empty()) truncate(child_strand(index), 0);
  return status;
}
Status Executor::child_tick(uint32_t index) {
  Strand& strand = child_strand(index);
  return strand.path.empty() ? start(strand, first_child(index)) : drive(strand);
}
void Executor::child_halt(uint32_t index) { truncate(child_strand(index), 0); }

uint32_t Executor::pop(Strand& strand, Status status) {
  const uint32_t tip = strand.path.back();
  strand.path.pop_back();
  if (!strand.checkpoints.empty() && strand.checkpoints.back() == strand.path.size()) strand.checkpoints.pop_back();
  set(tip, status);
  return tip;
}
// 位置 length より上をすべて先端から halt する
void Executor::truncate(Strand& strand, size_t length) {
  while (strand.path.size() > length) {
    const uint32_t tip = strand.path.back();
    if (is_leaf(tip)) {
      leaves_[definition_.nodes[tip].leaf]->halt();
    } else if (definition_.nodes[tip].kind == Kind::Decorator) {
      truncate(child_strand(tip), 0);
      leaves_[definition_.nodes[tip].leaf]->halt();
    } else if (is_parallel(definition_.nodes[tip].kind)) {
      uint32_t child_index = 0;
      for (uint32_t child = first_child(tip); child < definition_.nodes[tip].end; child = next_sibling(child), child_index++) {
        truncate(strands_[definition_.parallel_strands[tip] + child_index], 0);
        state_.parallel_done[child] = 0;
      }
    } else {
      state_.cursor[tip] = 0;
    }
    pop(strand, Status::Idle);
  }
}

}  // namespace kodama
