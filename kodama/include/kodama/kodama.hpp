// kodama — behavior tree core
//
// Design (vs BehaviorTree.CPP):
//  * Tree is flattened into contiguous arrays in DFS pre-order. Built-in
//    control nodes are executed by one switch-based interpreter (no virtual call,
//    no per-node mutex / clock / signal).
//  * Ports are resolved once at build time. In<T>/Out<T> hold a direct pointer to
//    a typed slot; reading a port is a pointer dereference. Literals are
//    converted once at build time into an anonymous slot.
//  * Each slot carries a version counter. "Pure" conditions (result depends only
//    on their input ports) are cached and re-evaluated only when an input
//    version changed -> Reactive nodes cost ~O(changed) instead of O(N).
//  * The running path is recorded (a "strand"); later ticks resume at its top
//    instead of walking down from the root, so a long-running action costs the
//    same at any depth. Fresh subtrees are evaluated by plain recursion.
//  * At most one clock read per tick (ctx.now). Timeout/Delay are plain
//    arithmetic, no threads.
//  * Single-threaded tick. Other threads talk to the tree through
//    Tree::post() (applied at the start of the next tick) and Tree::wake().
#pragma once
#include <algorithm>
#include <atomic>
#include <cassert>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeinfo>
#include <unordered_map>
#include <vector>

namespace kodama {

enum class Status : uint8_t { Idle, Running, Success, Failure };
using Clock = std::chrono::steady_clock;

struct Error : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// ------------------------------------------------------------------ parsing
template <typename T>
struct Parse;  // user may specialize: static T from(std::string_view)

template <typename T>
T parse_value(std::string_view s) {
  if constexpr (std::is_same_v<T, std::string>) {
    return std::string(s);
  } else if constexpr (std::is_same_v<T, bool>) {
    if (s == "true" || s == "1") return true;
    if (s == "false" || s == "0") return false;
    throw Error("cannot parse bool: " + std::string(s));
  } else if constexpr (std::is_arithmetic_v<T>) {
    T v{};
    auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size())
      throw Error("cannot parse number: " + std::string(s));
    return v;
  } else {
    return Parse<T>::from(s);
  }
}

// ------------------------------------------------------------------ blackboard
struct SlotBase {
  uint32_t version = 0;
  const std::type_info* type = nullptr;
  std::vector<uint8_t*> watchers;  // dirty flags of reactive nodes depending on this slot
  void bump() {
    ++version;
    for (auto* w : watchers) *w = 1;
  }
  virtual ~SlotBase() = default;
};
template <typename T>
struct Slot final : SlotBase {
  T value{};
  Slot() { type = &typeid(T); }
};

class Blackboard {
 public:
  template <typename T>
  Slot<T>* slot(const std::string& key) {
    auto it = index_.find(key);
    if (it != index_.end()) {
      auto* base = slots_[it->second].get();
      if (*base->type != typeid(T))
        throw Error("blackboard key '" + key + "' type mismatch: " + base->type->name() + " vs " +
                    typeid(T).name());
      return static_cast<Slot<T>*>(base);
    }
    auto s = std::make_unique<Slot<T>>();
    auto* raw = s.get();
    index_.emplace(key, slots_.size());
    slots_.push_back(std::move(s));
    return raw;
  }
  template <typename T>
  Slot<T>* anonymous(T v) {
    auto s = std::make_unique<Slot<T>>();
    s->value = std::move(v);
    auto* raw = s.get();
    slots_.push_back(std::move(s));
    return raw;
  }
  template <typename T>
  void set(const std::string& key, T v) {
    auto* s = slot<T>(key);
    s->value = std::move(v);
    s->bump();
  }
  template <typename T>
  const T& get(const std::string& key) {
    return slot<T>(key)->value;
  }
  bool has(const std::string& key) const { return index_.count(key) != 0; }

 private:
  std::vector<std::unique_ptr<SlotBase>> slots_;
  std::unordered_map<std::string, size_t> index_;  // build-time only
};

template <typename T>
class In {
 public:
  In() = default;
  explicit In(const Slot<T>* s) : s_(s) {}
  const T& get() const { return s_->value; }
  const T& operator*() const { return s_->value; }
  const T* operator->() const { return &s_->value; }
  uint32_t version() const { return s_->version; }

 private:
  const Slot<T>* s_ = nullptr;
};

template <typename T>
class Out {
 public:
  Out() = default;
  explicit Out(Slot<T>* s) : s_(s) {}
  void set(const T& v) {
    s_->value = v;
    s_->bump();
  }
  void set(T&& v) {
    s_->value = std::move(v);
    s_->bump();
  }
  T& ref() { return s_->value; }  // in-place edit; call touch() afterwards
  void touch() { s_->bump(); }

 private:
  Slot<T>* s_ = nullptr;
};

// ------------------------------------------------------------------ leaf API
struct Ctx {
  // Clock is read lazily: at most once per tick, and only if someone asks.
  Clock::time_point now() {
    if (!has_now_) { now_ = Clock::now(); has_now_ = true; }
    return now_;
  }
  uint64_t tick = 0;
  void new_tick() { has_now_ = false; ++tick; }

 private:
  Clock::time_point now_{};
  bool has_now_ = false;
};

class Leaf {
 public:
  virtual ~Leaf() = default;
  virtual Status tick(Ctx& ctx) = 0;  // may return Running
  virtual void halt() {}

  // pure == result depends only on input ports (no side effects, no hidden
  // state). Pure leaves are memoized on their input versions.
  bool pure = false;
  std::vector<SlotBase*> deps;  // input slots, filled by Binder
};

using Attrs = std::vector<std::pair<std::string, std::string>>;

class Binder {
 public:
  Binder(Blackboard& bb, const Attrs& attrs, Leaf* leaf) : bb_(bb), attrs_(attrs), leaf_(leaf) {}

  // value: "{key}" -> blackboard key, otherwise literal (converted now)
  template <typename T>
  In<T> in(std::string_view name, std::optional<T> def = std::nullopt) {
    const std::string* raw = find(name);
    const Slot<T>* s = nullptr;
    if (!raw) {
      if (!def) throw Error("missing input port '" + std::string(name) + "'");
      s = bb_.anonymous<T>(*def);
    } else if (auto key = bb_key(*raw)) {
      s = bb_.slot<T>(*key);
    } else {
      try {
        s = bb_.anonymous<T>(parse_value<T>(*raw));
      } catch (const std::exception& e) {
        throw Error("port '" + std::string(name) + "': " + e.what());
      }
    }
    leaf_->deps.push_back(const_cast<Slot<T>*>(s));
    return In<T>(s);
  }
  template <typename T>
  Out<T> out(std::string_view name) {
    const std::string* raw = find(name);
    if (!raw) throw Error("missing output port '" + std::string(name) + "'");
    auto key = bb_key(*raw);
    if (!key) throw Error("output port '" + std::string(name) + "' must be a {key}");
    return Out<T>(bb_.slot<T>(*key));
  }
  void set_pure(bool p = true) { leaf_->pure = p; }

 private:
  const std::string* find(std::string_view name) const {
    for (auto& [k, v] : attrs_)
      if (k == name) return &v;
    return nullptr;
  }
  static std::optional<std::string> bb_key(const std::string& v) {
    if (v.size() >= 2 && v.front() == '{' && v.back() == '}') return v.substr(1, v.size() - 2);
    return std::nullopt;
  }
  Blackboard& bb_;
  const Attrs& attrs_;
  Leaf* leaf_;
};

// ------------------------------------------------------------------ registry
class Registry {
 public:
  using Make = std::function<std::unique_ptr<Leaf>(Binder&)>;
  // T must be constructible as T(Binder&)
  template <typename T>
  void add(const std::string& id) {
    makers_[id] = [](Binder& b) -> std::unique_ptr<Leaf> { return std::make_unique<T>(b); };
  }
  void add(const std::string& id, Make m) { makers_[id] = std::move(m); }
  const Make* find(const std::string& id) const {
    auto it = makers_.find(id);
    return it == makers_.end() ? nullptr : &it->second;
  }

 private:
  std::unordered_map<std::string, Make> makers_;
};

// ------------------------------------------------------------------ tree
enum class Kind : uint8_t {
  Sequence,
  SequenceWithMemory,
  ReactiveSequence,
  Fallback,
  ReactiveFallback,
  Parallel,  // param = success threshold (all if <=0), param2 = failure threshold
  Inverter,
  ForceSuccess,
  ForceFailure,
  Repeat,          // param = cycles (-1 inf)
  Retry,           // param = attempts (-1 inf)
  Timeout,         // param = msec
  Delay,           // param = msec
  KeepRunningUntilFailure,
  Leaf,
};

struct Node {
  Kind kind;
  uint32_t end;    // one past last node of this subtree (pre-order)
  uint32_t leaf;   // index into leaves (Kind::Leaf)
  int32_t param = 0;
  int32_t param2 = 0;
};

class Tracer {
 public:
  virtual ~Tracer() = default;
  virtual void on_status(uint32_t node, Status prev, Status now, const Ctx& ctx) = 0;
};

// Execution model
//  * Fresh subtrees are evaluated by a plain recursion (enter). When it returns
//    Running, the running path is recorded while the recursion unwinds.
//  * The recorded path is kept in a "strand" (a flat stack, root -> leaf).
//    Following ticks resume at its top: nodes in between are not visited.
//  * Reactive* and Timeout on the path are "checkpoints" (strand.seg). They are
//    checked from the root side before the top is ticked.
//  * Parallel owns one strand per child; it sits at the top of its parent's
//    strand and drives the child strands.
class Tree {
 public:
  explicit Tree(std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>()) : bb_(std::move(bb)) {}
  ~Tree() { unregister(); }
  Tree(const Tree&) = delete;
  Tree& operator=(const Tree&) = delete;

  // --- execution
  Status tick() {
    drain_inbox();
    ctx_.new_tick();
    Strand& root = strands_[0];
    return root.v.empty() ? start(root, 0) : drive(root);
  }
  void halt() { truncate(strands_[0], 0); }

  // Sleep until timeout or wake(); returns true if woken.
  bool sleep(std::chrono::microseconds d) {
    std::unique_lock lk(wake_mu_);
    bool r = wake_cv_.wait_for(lk, d, [&] { return woken_; });
    woken_ = false;
    return r;
  }
  void wake() {
    {
      std::lock_guard lk(wake_mu_);
      woken_ = true;
    }
    wake_cv_.notify_one();
  }
  // Thread-safe: queue a mutation applied at the beginning of next tick.
  void post(std::function<void(Blackboard&)> f) {
    std::lock_guard lk(inbox_mu_);
    inbox_.push_back(std::move(f));
    inbox_nonempty_.store(true, std::memory_order_release);
  }

  Blackboard& blackboard() { return *bb_; }
  size_t size() const { return nodes_.size(); }
  void set_tracer(Tracer* t) { tracer_ = t; }
  const std::vector<std::string>& names() const { return names_; }
  Status status(uint32_t i) const { return status_[i]; }
  // current running path (root -> top) of the main strand, for inspection
  const std::vector<uint32_t>& running_path() const { return strands_[0].v; }

  // --- building (pre-order). Used by loaders / generated code.
  uint32_t begin(Kind k, int32_t p = 0, int32_t p2 = 0, std::string name = {}) {
    uint32_t i = (uint32_t)nodes_.size();
    nodes_.push_back(Node{ k, 0, 0, p, p2 });
    names_.push_back(name.empty() ? kind_name(k) : std::move(name));
    stack_.push_back(i);
    return i;
  }
  void end() {
    if (stack_.empty()) throw Error("end() without begin()");
    uint32_t i = stack_.back();
    stack_.pop_back();
    nodes_[i].end = (uint32_t)nodes_.size();
    validate(i);
  }
  uint32_t leaf(const Registry& reg, const std::string& id, const Attrs& attrs, std::string name = {}) {
    auto* make = reg.find(id);
    if (!make) throw Error("unknown node type '" + id + "'");
    uint32_t i = (uint32_t)nodes_.size();
    nodes_.push_back(Node{ Kind::Leaf, i + 1, (uint32_t)leaves_.size(), 0, 0 });
    names_.push_back(name.empty() ? id : std::move(name));
    // Binder needs the leaf pointer before construction; use a staging leaf
    struct Staging : kodama::Leaf { Status tick(Ctx&) override { return Status::Failure; } } staging;
    Binder b(*bb_, attrs, &staging);
    auto l = (*make)(b);
    l->deps = std::move(staging.deps);
    l->pure = l->pure || staging.pure;
    leaves_.push_back(std::move(l));
    return i;
  }
  void finalize() {
    if (!stack_.empty()) throw Error("unbalanced begin/end");
    if (nodes_.empty()) throw Error("empty tree");
    const size_t N = nodes_.size();
    status_.assign(N, Status::Idle);
    cursor_.assign(N, 0);
    loop_count_.assign(N, 0);
    delay_done_.assign(N, 0);
    deadline_.assign(N, {});
    par_done_.assign(N, 0);
    par_need_s_.assign(N, 0);
    par_need_f_.assign(N, 0);
    // pure-leaf memo
    memo_valid_.assign(leaves_.size(), 0);
    memo_status_.assign(leaves_.size(), Status::Idle);
    memo_off_.resize(leaves_.size() + 1);
    size_t off = 0;
    for (size_t l = 0; l < leaves_.size(); l++) {
      memo_off_[l] = (uint32_t)off;
      off += leaves_[l]->pure ? leaves_[l]->deps.size() : 0;
    }
    memo_off_[leaves_.size()] = (uint32_t)off;
    memo_seen_.assign(off, 0);
    // reactive guard prefix + push-based invalidation
    unregister();
    dirty_.assign(N, 1);
    prefix_end_.assign(N, 0);
    for (uint32_t i = 0; i < N; i++) {
      if (!is_reactive(i)) continue;
      uint32_t c = first_child(i);
      while (c < nodes_[i].end && is_leaf(c) && leaves_[nodes_[c].leaf]->pure) {
        for (auto* slot : leaves_[nodes_[c].leaf]->deps) {
          auto& w = slot->watchers;
          if (std::find(w.begin(), w.end(), &dirty_[i]) == w.end()) {
            w.push_back(&dirty_[i]);
            registered_.emplace_back(slot, &dirty_[i]);
          }
        }
        c = next_sibling(c);
      }
      prefix_end_[i] = c;
    }
    // strands: [0] main, one scratch per reactive, one per parallel child.
    // Capacity = longest root-to-leaf chain, so ticks never allocate.
    uint32_t maxd = 0;
    {
      std::vector<uint32_t> depth(N, 1);
      for (uint32_t i = 0; i < N; i++)
        for (uint32_t c = first_child(i); c < nodes_[i].end; c = next_sibling(c)) depth[c] = depth[i] + 1;
      for (auto d : depth) maxd = std::max(maxd, d);
    }
    rscr_.assign(N, 0);
    pstr_.assign(N, 0);
    size_t ns = 1;
    for (uint32_t i = 0; i < N; i++) {
      if (is_reactive(i)) rscr_[i] = (uint32_t)ns++;
      if (nodes_[i].kind == Kind::Parallel) {
        int total = 0;
        for (uint32_t c = first_child(i); c < nodes_[i].end; c = next_sibling(c)) total++;
        const Node& n = nodes_[i];
        // >0: absolute, <0: total + p + 1 (-1 == all), 0: all (success) / 1 (failure)
        par_need_s_[i] = n.param > 0 ? n.param : (n.param < 0 ? total + n.param + 1 : total);
        par_need_f_[i] = n.param2 > 0 ? n.param2 : (n.param2 < 0 ? total + n.param2 + 1 : 1);
        pstr_[i] = (uint32_t)ns;
        ns += (size_t)total;
      }
    }
    strands_.assign(ns, {});
    for (auto& s : strands_) {
      s.v.reserve(maxd);
      s.seg.reserve(maxd);
    }
  }

  static std::string kind_name(Kind k) {
    switch (k) {
      case Kind::Sequence: return "Sequence";
      case Kind::SequenceWithMemory: return "SequenceWithMemory";
      case Kind::ReactiveSequence: return "ReactiveSequence";
      case Kind::Fallback: return "Fallback";
      case Kind::ReactiveFallback: return "ReactiveFallback";
      case Kind::Parallel: return "Parallel";
      case Kind::Inverter: return "Inverter";
      case Kind::ForceSuccess: return "ForceSuccess";
      case Kind::ForceFailure: return "ForceFailure";
      case Kind::Repeat: return "Repeat";
      case Kind::Retry: return "Retry";
      case Kind::Timeout: return "Timeout";
      case Kind::Delay: return "Delay";
      case Kind::KeepRunningUntilFailure: return "KeepRunningUntilFailure";
      case Kind::Leaf: return "Leaf";
    }
    return "?";
  }

 private:
  struct Strand {
    std::vector<uint32_t> v;    // running path, root side first
    std::vector<uint32_t> seg;  // positions in v of checkpoints (Reactive*, Timeout)
  };
  // what a pass-through node asks for: 0 enter child c, 1 stay (Running), 2 finished with s
  struct Act { uint8_t t; uint32_t c; Status s; };
  static Act a_push(uint32_t c) { return { 0, c, Status::Idle }; }
  static Act a_yield() { return { 1, 0, Status::Running }; }
  static Act a_done(Status s) { return { 2, 0, s }; }

  // ---------------------------------------------------------------- helpers
  uint32_t first_child(uint32_t i) const { return i + 1; }
  uint32_t next_sibling(uint32_t c) const { return nodes_[c].end; }
  bool is_leaf(uint32_t i) const { return nodes_[i].kind == Kind::Leaf; }
  bool is_reactive(uint32_t i) const {
    return nodes_[i].kind == Kind::ReactiveSequence || nodes_[i].kind == Kind::ReactiveFallback;
  }
  bool is_checkpoint(uint32_t i) const { return is_reactive(i) || nodes_[i].kind == Kind::Timeout; }
  // nodes that only act when a child finishes (or, for Delay/KeepRunning, when resumed)
  bool is_pass(uint32_t i) const {
    switch (nodes_[i].kind) {
      case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: case Kind::Inverter:
      case Kind::ForceSuccess: case Kind::ForceFailure: case Kind::Repeat: case Kind::Retry:
      case Kind::KeepRunningUntilFailure: case Kind::Delay:
        return true;
      default: return false;
    }
  }
  static Status cont_of(Kind k) {
    return (k == Kind::Fallback || k == Kind::ReactiveFallback) ? Status::Failure : Status::Success;
  }
  static Status stop_of(Kind k) { return cont_of(k) == Status::Success ? Status::Failure : Status::Success; }

  void set(uint32_t i, Status s) {
    if (tracer_ && status_[i] != s) tracer_->on_status(i, status_[i], s, ctx_);
    status_[i] = s;
  }

  Status exec_leaf(uint32_t l) {
    Leaf& L = *leaves_[l];
    if (L.pure) {
      uint32_t b = memo_off_[l], e = memo_off_[l + 1];
      bool hit = memo_valid_[l];
      for (uint32_t k = b; hit && k < e; k++)
        if (memo_seen_[k] != L.deps[k - b]->version) hit = false;
      if (hit) return memo_status_[l];
      Status s = L.tick(ctx_);
      assert(s != Status::Running && "pure leaves must not return Running");
      for (uint32_t k = b; k < e; k++) memo_seen_[k] = L.deps[k - b]->version;
      memo_valid_[l] = 1;
      memo_status_[l] = s;
      return s;
    }
    return L.tick(ctx_);
  }

  // ---------------------------------------------------------------- fresh entry
  // Evaluate node i from scratch (recursively). If it ends Running, i is
  // appended to the strand being recorded (rec_) -- leaf first.
  Status enter(uint32_t i) {
    const size_t mark = rec_->v.size();
    Status s = enter_body(i);
    set(i, s);
    if (s == Status::Running) rec_->v.push_back(i);
    else rec_->v.resize(mark);
    return s;
  }
  Status enter_body(uint32_t i) {
    const Node& n = nodes_[i];
    switch (n.kind) {
      case Kind::Leaf: return exec_leaf(n.leaf);
      case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
        const Status cont = cont_of(n.kind), stop = stop_of(n.kind);
        uint32_t c = cursor_[i] ? cursor_[i] : first_child(i);  // SequenceWithMemory resumes at the failed child
        for (; c < n.end; c = next_sibling(c)) {
          Status s = enter(c);
          if (s == Status::Running) { cursor_[i] = c; return s; }
          if (s == stop) { cursor_[i] = n.kind == Kind::SequenceWithMemory ? c : 0; return s; }
        }
        cursor_[i] = 0;
        return cont;
      }
      case Kind::ReactiveSequence: case Kind::ReactiveFallback: {
        cursor_[i] = 0;
        dirty_[i] = 0;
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
        loop_count_[i] = 0;
        for (;;) {
          Status s = enter(first_child(i));
          if (s == Status::Running) return s;
          if (rep ? s == Status::Failure : s == Status::Success) return s;
          ++loop_count_[i];
          if (n.param >= 0 && loop_count_[i] >= n.param) return rep ? Status::Success : Status::Failure;
        }
      }
      case Kind::Timeout: {
        deadline_[i] = ctx_.now() + std::chrono::milliseconds(n.param);
        if (ctx_.now() >= deadline_[i]) return Status::Failure;  // msec <= 0
        return enter(first_child(i));
      }
      case Kind::Delay: {
        deadline_[i] = ctx_.now() + std::chrono::milliseconds(n.param);
        delay_done_[i] = 0;
        if (ctx_.now() < deadline_[i]) return Status::Running;  // waits at the top of the strand
        delay_done_[i] = 1;
        return enter(first_child(i));
      }
    }
    throw Error("bad node kind");
  }
  // children of reactive i from c onwards, each entered fresh
  Status scan_reactive(uint32_t i, uint32_t c) {
    const Status stop = stop_of(nodes_[i].kind);
    for (; c < nodes_[i].end; c = next_sibling(c)) {
      Status s = enter(c);
      if (s == Status::Running) { cursor_[i] = c; return s; }
      if (s == stop) return s;
    }
    return cont_of(nodes_[i].kind);
  }
  Status enter_parallel(uint32_t i) {
    const Node& n = nodes_[i];
    int succ = 0, fail = 0;
    uint32_t k = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
      Strand& cs = strands_[pstr_[i] + k];
      cs.v.clear();
      cs.seg.clear();
      Strand* save = rec_;
      rec_ = &cs;
      Status s = enter(c);
      rec_ = save;
      if (s == Status::Running) {
        seal(cs, 0);
        par_done_[c] = 0;
      } else {
        par_done_[c] = s == Status::Success ? 1 : 2;
        (s == Status::Success ? succ : fail)++;
      }
    }
    return parallel_result(i, succ, fail);
  }
  Status parallel_result(uint32_t i, int succ, int fail) {
    if (succ >= par_need_s_[i] || fail >= par_need_f_[i]) {
      uint32_t k = 0;
      for (uint32_t c = first_child(i); c < nodes_[i].end; c = next_sibling(c), k++) truncate(strands_[pstr_[i] + k], 0);
      return succ >= par_need_s_[i] ? Status::Success : Status::Failure;
    }
    return Status::Running;
  }

  // recorded path is leaf-first: flip it and register checkpoints
  void seal(Strand& S, size_t base) {
    std::reverse(S.v.begin() + (long)base, S.v.end());
    for (size_t p = base; p < S.v.size(); p++)
      if (is_checkpoint(S.v[p])) S.seg.push_back((uint32_t)p);
  }
  // enter c fresh and record its running path on top of S
  Status start(Strand& S, uint32_t c) {
    const size_t base = S.v.size();
    Strand* save = rec_;
    rec_ = &S;
    Status s = enter(c);
    rec_ = save;
    if (s == Status::Running) seal(S, base);
    return s;
  }

  // ---------------------------------------------------------------- resume
  Status drive(Strand& S) {
    // 1. checkpoints, root side first
    for (size_t k = 0; k < S.seg.size(); k++) {
      const uint32_t pos = S.seg[k];
      const uint32_t H = S.v[pos];
      if (nodes_[H].kind == Kind::Timeout) {
        if (ctx_.now() >= deadline_[H]) {  // expired: the child is not ticked again
          truncate(S, pos + 1);
          return finish(S, apply(S, a_done(Status::Failure)));
        }
        continue;
      }
      // reactive: re-check the children before the running one
      const Status stop = stop_of(nodes_[H].kind);
      uint32_t c = first_child(H);
      if (!dirty_[H] && cursor_[H] >= prefix_end_[H]) c = prefix_end_[H];  // guards unchanged
      dirty_[H] = 0;
      for (; c < cursor_[H]; c = next_sibling(c)) {
        Status s;
        if (is_leaf(c)) {  // common case (guards): no recording needed
          s = exec_leaf(nodes_[c].leaf);
          set(c, s);
          if (s == Status::Running) {  // an earlier child took over: drop the old path
            truncate(S, pos + 1);
            S.v.push_back(c);
            cursor_[H] = c;
            return s;
          }
        } else {
          Strand& X = strands_[rscr_[H]];
          X.v.clear();
          X.seg.clear();
          s = start(X, c);
          if (s == Status::Running) {  // an earlier child took over: drop the old path
            truncate(S, pos + 1);
            const uint32_t base = (uint32_t)S.v.size();
            S.v.insert(S.v.end(), X.v.begin(), X.v.end());
            for (uint32_t g : X.seg) S.seg.push_back(g + base);
            X.v.clear();
            X.seg.clear();
            cursor_[H] = c;
            return s;
          }
        }
        if (s == stop) {
          truncate(S, pos + 1);
          cursor_[H] = 0;
          return finish(S, apply(S, a_done(stop)));
        }
      }
    }
    // 2. tick the top, then propagate results downwards
    for (;;) {
      const uint32_t t = S.v.back();
      Res r;
      if (is_pass(t)) {
        r = apply(S, pt_resume(t));
      } else {
        Status s = is_leaf(t) ? exec_leaf(nodes_[t].leaf) : tick_parallel(t);
        if (s == Status::Running) return s;
        r = apply(S, a_done(s));
      }
      if (r.r != R::Exec) return finish(S, r);
    }
  }

  enum class R : uint8_t { Running, Done, Exec };
  struct Res { R r; Status s; };
  static Status finish(Strand&, Res r) { return r.r == R::Running ? Status::Running : r.s; }

  // Apply an action to the top of S. a_done pops the top and hands the result
  // to the node below it, repeatedly, until something keeps running.
  Res apply(Strand& S, Act a) {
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
      if (is_pass(p)) {
        a = pt_child_done(p, t, s);
      } else if (nodes_[p].kind == Kind::Timeout) {
        a = a_done(s);
      } else {  // reactive: its running child finished, continue with the next ones
        cursor_[p] = 0;
        if (s == stop_of(nodes_[p].kind)) { a = a_done(s); continue; }
        Status r = scan_after(S, p, next_sibling(t));
        if (r == Status::Running) return { R::Running, r };
        a = a_done(r);
      }
    }
  }
  Status scan_after(Strand& S, uint32_t H, uint32_t c) {
    const Status stop = stop_of(nodes_[H].kind);
    for (; c < nodes_[H].end; c = next_sibling(c)) {
      Status s = start(S, c);
      if (s == Status::Running) { cursor_[H] = c; return s; }
      if (s == stop) return s;
    }
    return cont_of(nodes_[H].kind);
  }

  // pass-through node t is the top of the strand (Delay waiting / KeepRunning)
  Act pt_resume(uint32_t i) {
    if (nodes_[i].kind == Kind::Delay) {
      if (ctx_.now() < deadline_[i]) return a_yield();
      delay_done_[i] = 1;
    }
    return a_push(first_child(i));
  }
  // child c of pass-through node i finished with s
  Act pt_child_done(uint32_t i, uint32_t c, Status s) {
    const Node& n = nodes_[i];
    switch (n.kind) {
      case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
        const Status cont = cont_of(n.kind), stop = stop_of(n.kind);
        if (s == stop) {
          cursor_[i] = n.kind == Kind::SequenceWithMemory ? c : 0;
          return a_done(stop);
        }
        const uint32_t nx = next_sibling(c);
        if (nx < n.end) { cursor_[i] = nx; return a_push(nx); }
        cursor_[i] = 0;
        return a_done(cont);
      }
      case Kind::Inverter: return a_done(s == Status::Success ? Status::Failure : Status::Success);
      case Kind::ForceSuccess: return a_done(Status::Success);
      case Kind::ForceFailure: return a_done(Status::Failure);
      case Kind::KeepRunningUntilFailure: return s == Status::Success ? a_yield() : a_done(s);
      case Kind::Repeat: case Kind::Retry: {
        const bool rep = n.kind == Kind::Repeat;
        if (rep ? s == Status::Failure : s == Status::Success) return a_done(s);
        ++loop_count_[i];
        if (n.param >= 0 && loop_count_[i] >= n.param) return a_done(rep ? Status::Success : Status::Failure);
        return a_push(c);
      }
      default: return a_done(s);  // Delay
    }
  }

  Status tick_parallel(uint32_t i) {
    const Node& n = nodes_[i];
    int succ = 0, fail = 0;
    uint32_t k = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
      uint8_t d = par_done_[c];
      if (!d) {
        Strand& cs = strands_[pstr_[i] + k];
        Status s = cs.v.empty() ? start(cs, c) : drive(cs);
        if (s != Status::Running) d = par_done_[c] = s == Status::Success ? 1 : 2;
      }
      if (d == 1) succ++;
      else if (d == 2) fail++;
    }
    return parallel_result(i, succ, fail);
  }

  uint32_t pop(Strand& S, Status s) {
    const uint32_t t = S.v.back();
    S.v.pop_back();
    if (!S.seg.empty() && S.seg.back() == S.v.size()) S.seg.pop_back();
    set(t, s);
    return t;
  }
  // halt everything above position p (top first)
  void truncate(Strand& S, size_t p) {
    while (S.v.size() > p) {
      const uint32_t t = S.v.back();
      if (is_leaf(t)) {
        leaves_[nodes_[t].leaf]->halt();
      } else if (nodes_[t].kind == Kind::Parallel) {
        uint32_t k = 0;
        for (uint32_t c = first_child(t); c < nodes_[t].end; c = next_sibling(c), k++) {
          truncate(strands_[pstr_[t] + k], 0);
          par_done_[c] = 0;
        }
      } else {
        cursor_[t] = 0;
      }
      pop(S, Status::Idle);
    }
  }

  void unregister() {
    for (auto& [slot, flag] : registered_) {
      auto& w = slot->watchers;
      w.erase(std::remove(w.begin(), w.end(), flag), w.end());
    }
    registered_.clear();
  }

  void drain_inbox() {
    if (!inbox_nonempty_.load(std::memory_order_acquire)) return;
    std::vector<std::function<void(Blackboard&)>> q;
    {
      std::lock_guard lk(inbox_mu_);
      q.swap(inbox_);
      inbox_nonempty_.store(false, std::memory_order_relaxed);
    }
    for (auto& f : q) f(*bb_);
  }

  void validate(uint32_t i) {
    const Node& n = nodes_[i];
    int children = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c)) children++;
    switch (n.kind) {
      case Kind::Inverter: case Kind::ForceSuccess: case Kind::ForceFailure: case Kind::Repeat:
      case Kind::Retry: case Kind::Timeout: case Kind::Delay: case Kind::KeepRunningUntilFailure:
        if (children != 1) throw Error(names_[i] + ": decorator needs exactly 1 child");
        break;
      case Kind::Leaf: break;
      default:
        if (children < 1) throw Error(names_[i] + ": control node needs children");
    }
  }

  std::shared_ptr<Blackboard> bb_;
  // structure
  std::vector<Node> nodes_;
  std::vector<std::string> names_;
  std::vector<std::unique_ptr<Leaf>> leaves_;
  std::vector<uint32_t> stack_;  // build time only
  // per-node state
  std::vector<Status> status_;                  // last result (for tracing / inspection)
  std::vector<uint32_t> cursor_;                // Sequence/Fallback: child to resume; Reactive: running child
  std::vector<int64_t> loop_count_;             // Repeat / Retry: completed cycles
  std::vector<uint8_t> delay_done_;             // Delay: wait finished, child entered
  std::vector<Clock::time_point> deadline_;     // Timeout / Delay
  std::vector<uint8_t> par_done_;               // child of a Parallel: 0 running, 1 success, 2 failure
  std::vector<int32_t> par_need_s_, par_need_f_;  // Parallel thresholds (resolved at finalize)
  // pure-leaf memo
  std::vector<uint8_t> memo_valid_;
  std::vector<Status> memo_status_;
  std::vector<uint32_t> memo_off_;
  std::vector<uint32_t> memo_seen_;
  // reactive invalidation
  std::vector<uint8_t> dirty_;
  std::vector<uint32_t> prefix_end_;
  std::vector<std::pair<SlotBase*, uint8_t*>> registered_;
  // strands
  std::vector<Strand> strands_;
  std::vector<uint32_t> rscr_, pstr_;  // reactive scratch strand / first child strand of a Parallel
  Strand* rec_ = nullptr;              // strand being recorded by enter()
  // misc
  Ctx ctx_;
  Tracer* tracer_ = nullptr;
  std::mutex wake_mu_;
  std::condition_variable wake_cv_;
  bool woken_ = false;
  std::mutex inbox_mu_;
  std::vector<std::function<void(Blackboard&)>> inbox_;
  std::atomic<bool> inbox_nonempty_{ false };
};

}  // namespace kodama
