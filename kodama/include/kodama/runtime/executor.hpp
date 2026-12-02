#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/node/context.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/runtime/invalidation.hpp"
#include "kodama/runtime/memo.hpp"
#include "kodama/runtime/state.hpp"
#include "kodama/runtime/strand.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama {

//  * 新規のサブツリーは単純な再帰 (enter) で評価する。Running で戻った場合は
//    再帰を巻き戻しながら実行中パスを記録する。
//  * 記録したパスは Strand に保持し、次の tick はその先端から再開する。
//  * パス上の Reactive* / Timeout はチェックポイントとして、先端より先に検査する。
//  * Parallel は子ごとに strand を持ち、それらを駆動する。
class Executor : private Child::Ops {
 public:
  Executor(const TreeDef& def, std::vector<std::unique_ptr<Leaf>>& leaves, Invalidation& inv, Ctx& ctx);
  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  Status tick();
  void halt();
  void set_tracer(Tracer* t) { tracer_ = t; }
  const NodeState& state() const { return st_; }
  const std::vector<uint32_t>& running_path() const { return strands_[0].v; }

 private:
  // pass-through ノードの要求: 0 子 c に入る, 1 留まる (Running), 2 s で終了
  struct Act { uint8_t t; uint32_t c; Status s; };
  static Act a_push(uint32_t c) { return { 0, c, Status::Idle }; }
  static Act a_yield() { return { 1, 0, Status::Running }; }
  static Act a_done(Status s) { return { 2, 0, s }; }
  enum class R : uint8_t { Running, Done, Exec };
  struct Res { R r; Status s; };
  static Status finish(Res r) { return r.r == R::Running ? Status::Running : r.s; }

  uint32_t first_child(uint32_t i) const { return i + 1; }
  uint32_t next_sibling(uint32_t c) const { return def_.nodes[c].end; }
  Kind kind(uint32_t i) const { return def_.nodes[i].kind; }
  bool is_leaf(uint32_t i) const { return kind(i) == Kind::Leaf; }
  void set(uint32_t i, Status s) {
    if (tracer_ && st_.status[i] != s) tracer_->on_status(i, st_.status[i], s, ctx_);
    st_.status[i] = s;
  }
  Status exec_leaf(uint32_t l) { return memo_.eval(l, *leaves_[l], ctx_); }

  // 新規評価（再帰。実行中パスを rec_ に記録する）
  Status enter(uint32_t i);
  Status enter_body(uint32_t i);
  Status scan_reactive(uint32_t i, uint32_t c);
  Status enter_parallel(uint32_t i);
  Status parallel_result(uint32_t i, int succ, int fail);
  // Parallel はしきい値に達したらその場で決まる（ParallelAll は全部終わるまで決まらない）
  bool parallel_decided(uint32_t i, int succ, int fail) const {
    return kind(i) == Kind::Parallel && (succ >= def_.par_need_s[i] || fail >= def_.par_need_f[i]);
  }
  void seal(Strand& S, size_t base);
  Status start(Strand& S, uint32_t c);
  // 再開
  Status drive(Strand& S);
  Res apply(Strand& S, Act a);
  Status scan_after(Strand& S, uint32_t H, uint32_t c);
  Act pt_resume(uint32_t i);
  Act pt_child_done(uint32_t i, uint32_t c, Status s);
  Status tick_parallel(uint32_t i);
  uint32_t switch_pick(uint32_t i);
  Status tick_decorator(uint32_t i);
  Strand& child_strand(uint32_t i) { return strands_[def_.parallel_strands[i]]; }
  Status child_tick(uint32_t i) override;
  void child_halt(uint32_t i) override;
  bool child_running(uint32_t i) const override { return !strands_[def_.parallel_strands[i]].v.empty(); }
  uint32_t pop(Strand& S, Status s);
  void truncate(Strand& S, size_t p);

  const TreeDef& def_;
  std::vector<std::unique_ptr<Leaf>>& leaves_;
  Invalidation& inv_;
  Ctx& ctx_;
  NodeState st_;
  LeafMemo memo_;
  std::vector<Strand> strands_;
  Strand* rec_ = nullptr;  // enter() が記録中の strand
  Tracer* tracer_ = nullptr;
};

}  // namespace kodama
