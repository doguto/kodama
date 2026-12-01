#include "kodama/runtime/executor.hpp"

#include <algorithm>
#include <chrono>

namespace kodama {

Executor::Executor(const TreeDef& def, std::vector<std::unique_ptr<Leaf>>& leaves, Invalidation& inv, Ctx& ctx)
    : def_(def), leaves_(leaves), inv_(inv), ctx_(ctx) {
  st_.reset(def.size());
  memo_.init(leaves);
  // capacity = longest root-to-leaf chain, so ticks never allocate
  strands_.assign(def.strand_count, {});
  for (auto& s : strands_) {
    s.v.reserve(def.max_depth);
    s.seg.reserve(def.max_depth);
  }
}

Status Executor::tick() {
  Strand& root = strands_[0];
  return root.v.empty() ? start(root, 0) : drive(root);
}

void Executor::halt() { truncate(strands_[0], 0); }

// ---------------------------------------------------------------- fresh entry
// Evaluate node i from scratch (recursively). If it ends Running, i is
// appended to the strand being recorded (rec_) -- leaf first.
Status Executor::enter(uint32_t i) {
  const size_t mark = rec_->v.size();
  Status s = enter_body(i);
  set(i, s);
  if (s == Status::Running) rec_->v.push_back(i);
  else rec_->v.resize(mark);
  return s;
}
Status Executor::enter_body(uint32_t i) {
  const Node& n = def_.nodes[i];
  switch (n.kind) {
    case Kind::Leaf: return exec_leaf(n.leaf);
    case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
      const Status cont = cont_of(n.kind), stop = stop_of(n.kind);
      uint32_t c = st_.cursor[i] ? st_.cursor[i] : first_child(i);  // SequenceWithMemory resumes at the failed child
      for (; c < n.end; c = next_sibling(c)) {
        Status s = enter(c);
        if (s == Status::Running) { st_.cursor[i] = c; return s; }
        if (s == stop) { st_.cursor[i] = n.kind == Kind::SequenceWithMemory ? c : 0; return s; }
      }
      st_.cursor[i] = 0;
      return cont;
    }
    case Kind::ReactiveSequence: case Kind::ReactiveFallback: {
      st_.cursor[i] = 0;
      inv_.dirty(i) = 0;
      return scan_reactive(i, first_child(i));
    }
    case Kind::Parallel: return enter_parallel(i);
    case Kind::Inverter: {
      Status s = enter(first_child(i));
      if (s == Status::Success) return Status::Failure;
      if (s == Status::Failure) return Status::Success;
      return s;
    }
    case Kind::ForceSuccess: { Status s = enter(first_child(i)); return s == Status::Running ? s : Status::Success; }
    case Kind::ForceFailure: { Status s = enter(first_child(i)); return s == Status::Running ? s : Status::Failure; }
    case Kind::KeepRunningUntilFailure: {
      Status s = enter(first_child(i));
      return s == Status::Success ? Status::Running : s;  // stays at the top; re-enters the child next tick
    }
    case Kind::Repeat: case Kind::Retry: {
      const bool rep = n.kind == Kind::Repeat;
      st_.loop_count[i] = 0;
      for (;;) {
        Status s = enter(first_child(i));
        if (s == Status::Running) return s;
        if (rep ? s == Status::Failure : s == Status::Success) return s;
        ++st_.loop_count[i];
        if (n.param >= 0 && st_.loop_count[i] >= n.param) return rep ? Status::Success : Status::Failure;
      }
    }
    case Kind::Timeout: {
      st_.deadline[i] = ctx_.now() + std::chrono::milliseconds(n.param);
      if (ctx_.now() >= st_.deadline[i]) return Status::Failure;  // msec <= 0
      return enter(first_child(i));
    }
    case Kind::Delay: {
      st_.deadline[i] = ctx_.now() + std::chrono::milliseconds(n.param);
      st_.delay_done[i] = 0;
      if (ctx_.now() < st_.deadline[i]) return Status::Running;  // waits at the top of the strand
      st_.delay_done[i] = 1;
      return enter(first_child(i));
    }
  }
  throw Error("bad node kind");
}
// children of reactive i from c onwards, each entered fresh
Status Executor::scan_reactive(uint32_t i, uint32_t c) {
  const Status stop = stop_of(def_.nodes[i].kind);
  for (; c < def_.nodes[i].end; c = next_sibling(c)) {
    Status s = enter(c);
    if (s == Status::Running) { st_.cursor[i] = c; return s; }
    if (s == stop) return s;
  }
  return cont_of(def_.nodes[i].kind);
}
Status Executor::enter_parallel(uint32_t i) {
  const Node& n = def_.nodes[i];
  int succ = 0, fail = 0;
  uint32_t k = 0;
  for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
    Strand& cs = strands_[def_.parallel_strands[i] + k];
    cs.clear();
    Strand* save = rec_;
    rec_ = &cs;
    Status s = enter(c);
    rec_ = save;
    if (s == Status::Running) {
      seal(cs, 0);
      st_.par_done[c] = 0;
    } else {
      st_.par_done[c] = s == Status::Success ? 1 : 2;
      (s == Status::Success ? succ : fail)++;
    }
  }
  return parallel_result(i, succ, fail);
}
Status Executor::parallel_result(uint32_t i, int succ, int fail) {
  if (succ >= def_.par_need_s[i] || fail >= def_.par_need_f[i]) {
    uint32_t k = 0;
    for (uint32_t c = first_child(i); c < def_.nodes[i].end; c = next_sibling(c), k++) truncate(strands_[def_.parallel_strands[i] + k], 0);
    return succ >= def_.par_need_s[i] ? Status::Success : Status::Failure;
  }
  return Status::Running;
}

// recorded path is leaf-first: flip it and register checkpoints
void Executor::seal(Strand& S, size_t base) {
  std::reverse(S.v.begin() + (long)base, S.v.end());
  for (size_t p = base; p < S.v.size(); p++)
    if (is_checkpoint(kind(S.v[p]))) S.seg.push_back((uint32_t)p);
}
// enter c fresh and record its running path on top of S
Status Executor::start(Strand& S, uint32_t c) {
  const size_t base = S.v.size();
  Strand* save = rec_;
  rec_ = &S;
  Status s = enter(c);
  rec_ = save;
  if (s == Status::Running) seal(S, base);
  return s;
}

// ---------------------------------------------------------------- resume
Status Executor::drive(Strand& S) {
  // 1. checkpoints, root side first
  for (size_t k = 0; k < S.seg.size(); k++) {
    const uint32_t pos = S.seg[k];
    const uint32_t H = S.v[pos];
    if (def_.nodes[H].kind == Kind::Timeout) {
      if (ctx_.now() >= st_.deadline[H]) {  // expired: the child is not ticked again
        truncate(S, pos + 1);
        return finish(apply(S, a_done(Status::Failure)));
      }
      continue;
    }
    // reactive: re-check the children before the running one
    const Status stop = stop_of(def_.nodes[H].kind);
    uint32_t c = first_child(H);
    if (!inv_.dirty(H) && st_.cursor[H] >= inv_.prefix_end(H)) c = inv_.prefix_end(H);  // guards unchanged
    inv_.dirty(H) = 0;
    for (; c < st_.cursor[H]; c = next_sibling(c)) {
      Status s;
      if (is_leaf(c)) {  // common case (guards): no recording needed
        s = exec_leaf(def_.nodes[c].leaf);
        set(c, s);
        if (s == Status::Running) {  // an earlier child took over: drop the old path
          truncate(S, pos + 1);
          S.v.push_back(c);
          st_.cursor[H] = c;
          return s;
        }
      } else {
        Strand& X = strands_[def_.reactive_scratch[H]];
        X.clear();
        s = start(X, c);
        if (s == Status::Running) {  // an earlier child took over: drop the old path
          truncate(S, pos + 1);
          const uint32_t base = (uint32_t)S.v.size();
          S.v.insert(S.v.end(), X.v.begin(), X.v.end());
          for (uint32_t g : X.seg) S.seg.push_back(g + base);
          X.clear();
          st_.cursor[H] = c;
          return s;
        }
      }
      if (s == stop) {
        truncate(S, pos + 1);
        st_.cursor[H] = 0;
        return finish(apply(S, a_done(stop)));
      }
    }
  }
  // 2. tick the top, then propagate results downwards
  for (;;) {
    const uint32_t t = S.v.back();
    Res r;
    if (is_pass_through(kind(t))) {
      r = apply(S, pt_resume(t));
    } else {
      Status s = is_leaf(t) ? exec_leaf(def_.nodes[t].leaf) : tick_parallel(t);
      if (s == Status::Running) return s;
      r = apply(S, a_done(s));
    }
    if (r.r != R::Exec) return finish(r);
  }
}


// Apply an action to the top of S. a_done pops the top and hands the result
// to the node below it, repeatedly, until something keeps running.
Executor::Res Executor::apply(Strand& S, Act a) {
  for (;;) {
    uint32_t t;
    Status s;
    if (a.t == 0) {
      t = a.c;
      s = start(S, t);
      if (s == Status::Running) return { R::Running, s };
      if (S.v.empty()) return { R::Done, s };
    } else if (a.t == 1) {
      return { R::Running, Status::Running };
    } else {
      t = pop(S, a.s);
      s = a.s;
      if (S.v.empty()) return { R::Done, s };
    }
    const uint32_t p = S.v.back();
    if (is_pass_through(kind(p))) {
      a = pt_child_done(p, t, s);
    } else if (def_.nodes[p].kind == Kind::Timeout) {
      a = a_done(s);
    } else {  // reactive: its running child finished, continue with the next ones
      st_.cursor[p] = 0;
      if (s == stop_of(def_.nodes[p].kind)) { a = a_done(s); continue; }
      Status r = scan_after(S, p, next_sibling(t));
      if (r == Status::Running) return { R::Running, r };
      a = a_done(r);
    }
  }
}
Status Executor::scan_after(Strand& S, uint32_t H, uint32_t c) {
  const Status stop = stop_of(def_.nodes[H].kind);
  for (; c < def_.nodes[H].end; c = next_sibling(c)) {
    Status s = start(S, c);
    if (s == Status::Running) { st_.cursor[H] = c; return s; }
    if (s == stop) return s;
  }
  return cont_of(def_.nodes[H].kind);
}

// pass-through node t is the top of the strand (Delay waiting / KeepRunning)
Executor::Act Executor::pt_resume(uint32_t i) {
  if (def_.nodes[i].kind == Kind::Delay) {
    if (ctx_.now() < st_.deadline[i]) return a_yield();
    st_.delay_done[i] = 1;
  }
  return a_push(first_child(i));
}
// child c of pass-through node i finished with s
Executor::Act Executor::pt_child_done(uint32_t i, uint32_t c, Status s) {
  const Node& n = def_.nodes[i];
  switch (n.kind) {
    case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
      const Status cont = cont_of(n.kind), stop = stop_of(n.kind);
      if (s == stop) {
        st_.cursor[i] = n.kind == Kind::SequenceWithMemory ? c : 0;
        return a_done(stop);
      }
      const uint32_t nx = next_sibling(c);
      if (nx < n.end) { st_.cursor[i] = nx; return a_push(nx); }
      st_.cursor[i] = 0;
      return a_done(cont);
    }
    case Kind::Inverter: return a_done(s == Status::Success ? Status::Failure : Status::Success);
    case Kind::ForceSuccess: return a_done(Status::Success);
    case Kind::ForceFailure: return a_done(Status::Failure);
    case Kind::KeepRunningUntilFailure: return s == Status::Success ? a_yield() : a_done(s);
    case Kind::Repeat: case Kind::Retry: {
      const bool rep = n.kind == Kind::Repeat;
      if (rep ? s == Status::Failure : s == Status::Success) return a_done(s);
      ++st_.loop_count[i];
      if (n.param >= 0 && st_.loop_count[i] >= n.param) return a_done(rep ? Status::Success : Status::Failure);
      return a_push(c);
    }
    default: return a_done(s);  // Delay
  }
}

Status Executor::tick_parallel(uint32_t i) {
  const Node& n = def_.nodes[i];
  int succ = 0, fail = 0;
  uint32_t k = 0;
  for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
    uint8_t d = st_.par_done[c];
    if (!d) {
      Strand& cs = strands_[def_.parallel_strands[i] + k];
      Status s = cs.v.empty() ? start(cs, c) : drive(cs);
      if (s != Status::Running) d = st_.par_done[c] = s == Status::Success ? 1 : 2;
    }
    if (d == 1) succ++;
    else if (d == 2) fail++;
  }
  return parallel_result(i, succ, fail);
}

uint32_t Executor::pop(Strand& S, Status s) {
  const uint32_t t = S.v.back();
  S.v.pop_back();
  if (!S.seg.empty() && S.seg.back() == S.v.size()) S.seg.pop_back();
  set(t, s);
  return t;
}
// halt everything above position p (top first)
void Executor::truncate(Strand& S, size_t p) {
  while (S.v.size() > p) {
    const uint32_t t = S.v.back();
    if (is_leaf(t)) {
      leaves_[def_.nodes[t].leaf]->halt();
    } else if (def_.nodes[t].kind == Kind::Parallel) {
      uint32_t k = 0;
      for (uint32_t c = first_child(t); c < def_.nodes[t].end; c = next_sibling(c), k++) {
        truncate(strands_[def_.parallel_strands[t] + k], 0);
        st_.par_done[c] = 0;
      }
    } else {
      st_.cursor[t] = 0;
    }
    pop(S, Status::Idle);
  }
}

}  // namespace kodama
