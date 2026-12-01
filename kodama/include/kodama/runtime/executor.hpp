#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/node/context.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/runtime/invalidation.hpp"
#include "kodama/runtime/memo.hpp"
#include "kodama/runtime/state.hpp"
#include "kodama/runtime/strand.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama {

// Runs one tree instance.
//  * Fresh subtrees are evaluated by plain recursion (enter). When it returns
//    Running, the running path is recorded while the recursion unwinds.
//  * The recorded path lives in a Strand; later ticks resume at its top.
//  * Reactive* / Timeout on the path are checkpoints, checked before the top.
//  * Parallel owns one strand per child and drives them.
class Executor {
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
  // what a pass-through node asks for: 0 enter child c, 1 stay (Running), 2 finished with s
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

  // fresh entry (recursive, records the running path into rec_)
  Status enter(uint32_t i);
  Status enter_body(uint32_t i);
  Status scan_reactive(uint32_t i, uint32_t c);
  Status enter_parallel(uint32_t i);
  Status parallel_result(uint32_t i, int succ, int fail);
  void seal(Strand& S, size_t base);
  Status start(Strand& S, uint32_t c);
  // resume
  Status drive(Strand& S);
  Res apply(Strand& S, Act a);
  Status scan_after(Strand& S, uint32_t H, uint32_t c);
  Act pt_resume(uint32_t i);
  Act pt_child_done(uint32_t i, uint32_t c, Status s);
  Status tick_parallel(uint32_t i);
  uint32_t pop(Strand& S, Status s);
  void truncate(Strand& S, size_t p);

  const TreeDef& def_;
  std::vector<std::unique_ptr<Leaf>>& leaves_;
  Invalidation& inv_;
  Ctx& ctx_;
  NodeState st_;
  LeafMemo memo_;
  std::vector<Strand> strands_;
  Strand* rec_ = nullptr;  // strand being recorded by enter()
  Tracer* tracer_ = nullptr;
};

}  // namespace kodama
