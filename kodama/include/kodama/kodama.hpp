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
//  * One clock read per tick (ctx.now). Timeout/Delay are plain arithmetic, no
//    threads.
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

enum class Engine : uint8_t { Recursive, SuperNode, Strand, Hybrid };

class Tracer {
 public:
  virtual ~Tracer() = default;
  virtual void on_status(uint32_t node, Status prev, Status now, const Ctx& ctx) = 0;
};

class Tree {
 public:
  // --- execution
  Status tick() {
    drain_inbox();
    ctx_.new_tick();
    Status s = engine_ == Engine::Recursive ? exec(0) : tick_engine();
    if (s != Status::Running) reset_completed();
    return s;
  }
  void halt() {
    if (engine_ == Engine::Recursive) halt_node(0);
    else halt_engine();
  }
  // experiment: execution engine, choose before finalize()
  static inline Engine default_engine = Engine::Recursive;
  void set_engine(Engine e) { engine_ = e; }
  Engine engine() const { return engine_; }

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

  // --- building (pre-order). Used by Builder / loaders / generated code.
  uint32_t begin(Kind k, int32_t p = 0, int32_t p2 = 0, std::string name = {}) {
    uint32_t i = (uint32_t)nodes_.size();
    nodes_.push_back(Node{ k, 0, 0, p, p2 });
    names_.push_back(name.empty() ? kind_name(k) : std::move(name));
    stack_.push_back(i);
    return i;
  }
  void end() {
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
    status_.assign(nodes_.size(), Status::Idle);
    cursor_.assign(nodes_.size(), 0);
    loop_count_.assign(nodes_.size(), 0);
    delay_done_.assign(nodes_.size(), 0);
    deadline_.assign(nodes_.size(), {});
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
    // push-based invalidation for reactive nodes: the leading run of pure leaf
    // children ("guard prefix") is skipped while none of its inputs changed.
    unregister();
    dirty_.assign(nodes_.size(), 1);
    prefix_end_.assign(nodes_.size(), 0);
    for (uint32_t i = 0; i < nodes_.size(); i++) {
      Kind k = nodes_[i].kind;
      if (k != Kind::ReactiveSequence && k != Kind::ReactiveFallback) continue;
      uint32_t c = first_child(i);
      while (c < nodes_[i].end && nodes_[c].kind == Kind::Leaf && leaves_[nodes_[c].leaf]->pure) {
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
    prepare_engines();
  }
  explicit Tree(std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>()) : bb_(std::move(bb)) {}
  ~Tree() { unregister(); }
  Tree(const Tree&) = delete;
  Tree& operator=(const Tree&) = delete;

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
  // ---------------------------------------------------------------- exec
  uint32_t first_child(uint32_t i) const { return i + 1; }
  uint32_t next_sibling(uint32_t c) const { return nodes_[c].end; }

  void set(uint32_t i, Status s) {
    if (tracer_ && status_[i] != s) tracer_->on_status(i, status_[i], s, ctx_);
    status_[i] = s;
  }

  Status exec(uint32_t i) {
    const Node& n = nodes_[i];
    // Hybrid engine: record the running path while the recursion unwinds
    const size_t rec_mark = rec_ ? rec_->v.size() : 0;
    Status s;
    switch (n.kind) {
      case Kind::Leaf: s = exec_leaf(n.leaf); break;
      case Kind::Sequence: s = exec_ordered(i, /*memory*/ false, Status::Success, Status::Failure); break;
      case Kind::SequenceWithMemory: s = exec_ordered(i, true, Status::Success, Status::Failure); break;
      case Kind::Fallback: s = exec_ordered(i, false, Status::Failure, Status::Success); break;
      case Kind::ReactiveSequence: s = exec_reactive(i, Status::Success, Status::Failure); break;
      case Kind::ReactiveFallback: s = exec_reactive(i, Status::Failure, Status::Success); break;
      case Kind::Parallel: s = exec_parallel(i); break;
      case Kind::Inverter: {
        s = exec(first_child(i));
        if (s == Status::Success) s = Status::Failure;
        else if (s == Status::Failure) s = Status::Success;
        break;
      }
      case Kind::ForceSuccess: {
        s = exec(first_child(i));
        if (s != Status::Running) s = Status::Success;
        break;
      }
      case Kind::ForceFailure: {
        s = exec(first_child(i));
        if (s != Status::Running) s = Status::Failure;
        break;
      }
      case Kind::KeepRunningUntilFailure: {
        s = exec(first_child(i));
        if (s == Status::Success) s = Status::Running;
        break;
      }
      case Kind::Repeat:
      case Kind::Retry: s = exec_loop(i); break;
      case Kind::Timeout: {
        if (status_[i] != Status::Running) deadline_[i] = ctx_.now() + std::chrono::milliseconds(n.param);
        s = exec(first_child(i));
        if (s == Status::Running && ctx_.now() >= deadline_[i]) {
          halt_node(first_child(i));
          s = Status::Failure;
        }
        break;
      }
      case Kind::Delay: {
        if (status_[i] != Status::Running) {
          deadline_[i] = ctx_.now() + std::chrono::milliseconds(n.param);
          delay_done_[i] = 0;
        }
        if (!delay_done_[i]) {
          if (ctx_.now() < deadline_[i]) { s = Status::Running; break; }
          delay_done_[i] = 1;
        }
        s = exec(first_child(i));
        break;
      }
      default: throw Error("bad node kind");
    }
    set(i, s);
    if (rec_) {
      if (s == Status::Running) rec_->v.push_back(i);
      else rec_->v.resize(rec_mark);
    }
    return s;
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

  // Sequence (cont=Success, stop=Failure) / Fallback (cont=Failure, stop=Success)
  Status exec_ordered(uint32_t i, bool memory, Status cont, Status stop) {
    uint32_t c = cursor_[i] ? cursor_[i] : first_child(i);
    const uint32_t end = nodes_[i].end;
    while (c < end) {
      Status s = exec(c);
      if (s == Status::Running) {
        cursor_[i] = c;
        return s;
      }
      if (s == stop) {
        cursor_[i] = memory ? c : 0;
        reset_subtree(i);
        return stop;
      }
      c = next_sibling(c);
    }
    cursor_[i] = 0;
    reset_subtree(i);
    return cont;
  }

  // Re-evaluates children from the first one every tick. Pure conditions are
  // memoized, so unchanged conditions cost a few loads.
  Status exec_reactive(uint32_t i, Status cont, Status stop) {
    const uint32_t end = nodes_[i].end;
    uint32_t c = first_child(i);
    // fast path: guard prefix unchanged since last tick, and we were already
    // past it -> every guard still yields `cont`; jump straight after it.
    if (!dirty_[i] && cursor_[i] && cursor_[i] >= prefix_end_[i]) c = prefix_end_[i];
    dirty_[i] = 0;
    for (; c < end; c = next_sibling(c)) {
      Status s = exec(c);
      if (s == Status::Running) {
        uint32_t prev = cursor_[i];
        if (prev && prev != c) halt_node(prev);
        cursor_[i] = c;
        return s;
      }
      if (s == stop) {
        if (cursor_[i]) halt_node(cursor_[i]);
        cursor_[i] = 0;
        return stop;
      }
    }
    cursor_[i] = 0;
    return cont;
  }

  Status exec_parallel(uint32_t i) {
    const Node& n = nodes_[i];
    int total = 0, succ = 0, fail = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c)) total++;
    // >0: absolute, <0: total + p + 1 (-1 == all), 0: all (success) / 1 (failure)
    int need_s = n.param > 0 ? n.param : (n.param < 0 ? total + n.param + 1 : total);
    int need_f = n.param2 > 0 ? n.param2 : (n.param2 < 0 ? total + n.param2 + 1 : 1);
    bool running = false;
    uint32_t k = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
      Status s = status_[c];
      if (s != Status::Success && s != Status::Failure) {
        if (rec_) {  // Hybrid: each branch records into its own strand
          Strand& cs = strands_[pstr_[i] + k];
          Strand* save = rec_;
          cs.v.clear();
          cs.seg.clear();
          rec_ = &cs;
          s = exec(c);
          rec_ = save;
          seal(cs, 0);
        } else {
          s = exec(c);
        }
      }
      if (s == Status::Success) succ++;
      else if (s == Status::Failure) fail++;
      else running = true;
    }
    if (succ >= need_s || fail >= need_f) {
      for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c)) halt_node(c);
      if (rec_)
        for (uint32_t j = 0; j < k; j++) { strands_[pstr_[i] + j].v.clear(); strands_[pstr_[i] + j].seg.clear(); }
      reset_subtree(i);
      return succ >= need_s ? Status::Success : Status::Failure;
    }
    (void)running;
    return Status::Running;
  }

  Status exec_loop(uint32_t i) {
    const Node& n = nodes_[i];
    const bool repeat = n.kind == Kind::Repeat;
    if (status_[i] != Status::Running) loop_count_[i] = 0;
    for (;;) {
      Status s = exec(first_child(i));
      if (s == Status::Running) return s;
      if (repeat ? s == Status::Failure : s == Status::Success) return s;
      ++loop_count_[i];
      status_[first_child(i)] = Status::Idle;
      if (n.param >= 0 && loop_count_[i] >= n.param) return repeat ? Status::Success : Status::Failure;
    }
  }

  void halt_node(uint32_t i) {
    if (status_[i] != Status::Running) {
      status_[i] = Status::Idle;
      return;
    }
    const Node& n = nodes_[i];
    if (n.kind == Kind::Leaf) {
      leaves_[n.leaf]->halt();
    } else {
      for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c)) halt_node(c);
      cursor_[i] = 0;
    }
    set(i, Status::Idle);
  }

  // children of a completed control: mark idle so the next entry restarts them
  void reset_subtree(uint32_t i) {
    for (uint32_t c = first_child(i); c < nodes_[i].end; c = next_sibling(c))
      if (status_[c] != Status::Running) status_[c] = Status::Idle;
  }
  void reset_completed() {
    status_[0] = Status::Idle;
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

  // ======================================================================
  // Experimental execution engines (selected by Tree::engine_)
  //   Recursive : exec() walks from the root every tick (original)
  //   SuperNode : stacks owned by "super nodes" (Reactive*, Timeout, Parallel);
  //               recursion only between super nodes
  //   Strand    : one flat stack per concurrent path (fork at Parallel);
  //               Reactive/Timeout are inline "segment heads" checked in a loop
  // Pass-through nodes (Sequence, Fallback, decorators, Repeat, Delay...) are
  // shared by both stack engines through pt_enter / pt_resume / pt_child_done.
  // ======================================================================
  using Stk = std::vector<uint32_t>;
  struct Act { uint8_t t; uint32_t c; Status s; };  // t: 0 push, 1 yield (Running), 2 done
  static Act a_push(uint32_t c) { return { 0, c, Status::Idle }; }
  static Act a_yield() { return { 1, 0, Status::Running }; }
  static Act a_done(Status s) { return { 2, 0, s }; }
  enum class R : uint8_t { Running, Done, Exec };
  struct Res { R r; Status s; };

  bool is_leaf(uint32_t i) const { return nodes_[i].kind == Kind::Leaf; }
  bool is_reactive(uint32_t i) const {
    return nodes_[i].kind == Kind::ReactiveSequence || nodes_[i].kind == Kind::ReactiveFallback;
  }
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

  Act pt_enter(uint32_t i) {
    const Node& n = nodes_[i];
    switch (n.kind) {
      case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
        uint32_t c = cursor_[i] ? cursor_[i] : first_child(i);
        cursor_[i] = c;
        return a_push(c);
      }
      case Kind::Repeat: case Kind::Retry: loop_count_[i] = 0; return a_push(first_child(i));
      case Kind::Delay:
        deadline_[i] = ctx_.now() + std::chrono::milliseconds(n.param);
        delay_done_[i] = 0;
        return pt_resume(i);
      default: return a_push(first_child(i));
    }
  }
  Act pt_resume(uint32_t i) {  // pass-through node is top of stack after a yield
    if (nodes_[i].kind == Kind::Delay) {
      if (ctx_.now() < deadline_[i]) return a_yield();
      delay_done_[i] = 1;
    }
    return a_push(first_child(i));
  }
  Act pt_child_done(uint32_t i, uint32_t c, Status s) {
    const Node& n = nodes_[i];
    switch (n.kind) {
      case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
        Status cont = cont_of(n.kind), stop = stop_of(n.kind);
        if (s == stop) {
          cursor_[i] = n.kind == Kind::SequenceWithMemory ? c : 0;
          reset_subtree(i);
          return a_done(stop);
        }
        uint32_t nx = next_sibling(c);
        if (nx < n.end) { cursor_[i] = nx; return a_push(nx); }
        cursor_[i] = 0;
        reset_subtree(i);
        return a_done(cont);
      }
      case Kind::Inverter: return a_done(s == Status::Success ? Status::Failure : Status::Success);
      case Kind::ForceSuccess: return a_done(Status::Success);
      case Kind::ForceFailure: return a_done(Status::Failure);
      case Kind::KeepRunningUntilFailure: return s == Status::Success ? a_yield() : a_done(s);
      case Kind::Repeat: case Kind::Retry: {
        bool rep = n.kind == Kind::Repeat;
        if (rep ? s == Status::Failure : s == Status::Success) return a_done(s);
        ++loop_count_[i];
        if (n.param >= 0 && loop_count_[i] >= n.param) return a_done(rep ? Status::Success : Status::Failure);
        status_[c] = Status::Idle;
        return a_push(c);
      }
      default: return a_done(s);  // Delay
    }
  }

  // ---------------------------------------------------------------- SuperNode
  bool is_super(uint32_t i) const {
    Kind k = nodes_[i].kind;
    return k == Kind::ReactiveSequence || k == Kind::ReactiveFallback || k == Kind::Timeout || k == Kind::Parallel;
  }
  Stk& stk(uint32_t i, uint32_t k) { return stks_[stk_off_[i] + k]; }
  void spush(Stk& st, uint32_t c) {
    st.push_back(c);
    set(c, Status::Running);
    fresh_[c] = 1;
  }
  uint32_t spop(Stk& st, Status s) {
    uint32_t t = st.back();
    st.pop_back();
    set(t, s);
    return t;
  }
  Res applyA(Stk& st, Act a) {
    for (;;) {
      if (a.t == 0) {
        spush(st, a.c);
        if (is_pass(a.c)) { a = pt_enter(a.c); continue; }
        return { R::Exec, Status::Idle };
      }
      if (a.t == 1) return { R::Running, Status::Running };
      uint32_t t = spop(st, a.s);
      if (st.empty()) return { R::Done, a.s };
      a = pt_child_done(st.back(), t, a.s);
    }
  }
  Status driveA(Stk& st) {
    for (;;) {
      uint32_t t = st.back();
      Res r;
      if (is_pass(t)) {
        r = applyA(st, pt_resume(t));
      } else {
        Status s = is_leaf(t) ? exec_leaf(nodes_[t].leaf) : super_tick(t);
        if (s == Status::Running) return s;
        r = applyA(st, a_done(s));
      }
      if (r.r == R::Running) return Status::Running;
      if (r.r == R::Done) return r.s;
    }
  }
  Status startA(Stk& st, uint32_t c) {
    Res r = applyA(st, a_push(c));
    if (r.r == R::Exec) return driveA(st);
    return r.r == R::Running ? Status::Running : r.s;
  }
  void halt_stackA(Stk& st) {
    while (!st.empty()) {
      uint32_t t = st.back();
      if (is_leaf(t)) leaves_[nodes_[t].leaf]->halt();
      else if (is_super(t)) super_halt(t);
      else cursor_[t] = 0;
      st.pop_back();
      set(t, Status::Idle);
    }
  }
  Status super_tick(uint32_t i) {
    const Node& n = nodes_[i];
    bool fresh = fresh_[i];
    fresh_[i] = 0;
    switch (n.kind) {
      case Kind::Timeout: {
        Stk& st = stk(i, 0);
        Status s;
        if (fresh) {
          deadline_[i] = ctx_.now() + std::chrono::milliseconds(n.param);
          s = startA(st, first_child(i));
        } else {
          s = driveA(st);
        }
        if (s == Status::Running && ctx_.now() >= deadline_[i]) {
          halt_stackA(st);
          return Status::Failure;
        }
        return s;
      }
      case Kind::ReactiveSequence: case Kind::ReactiveFallback: {
        Status cont = cont_of(n.kind), stop = stop_of(n.kind);
        if (fresh) cursor_[i] = 0;
        uint32_t c = first_child(i);
        if (!dirty_[i] && cursor_[i] && cursor_[i] >= prefix_end_[i]) c = prefix_end_[i];
        dirty_[i] = 0;
        uint8_t& act = ract_[i];
        for (; c < n.end; c = next_sibling(c)) {
          Status s;
          if (cursor_[i] == c) {
            s = driveA(stk(i, act));
            if (s == Status::Running) return s;
            cursor_[i] = 0;
          } else {
            Stk& sc = stk(i, act ^ 1);
            sc.clear();
            if (is_leaf(c)) {
              s = exec_leaf(nodes_[c].leaf);
              set(c, s);
              if (s == Status::Running) sc.push_back(c);
            } else {
              s = startA(sc, c);
            }
            if (s == Status::Running) {
              if (cursor_[i]) halt_stackA(stk(i, act));
              act ^= 1;
              cursor_[i] = c;
              return s;
            }
          }
          if (s == stop) {
            if (cursor_[i]) { halt_stackA(stk(i, act)); cursor_[i] = 0; }
            return stop;
          }
        }
        cursor_[i] = 0;
        return cont;
      }
      case Kind::Parallel: {
        int total = 0, succ = 0, fail = 0;
        uint32_t k = 0;
        for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
          total++;
          if (fresh) { status_[c] = Status::Idle; stk(i, k).clear(); }
        }
        int need_s = n.param > 0 ? n.param : (n.param < 0 ? total + n.param + 1 : total);
        int need_f = n.param2 > 0 ? n.param2 : (n.param2 < 0 ? total + n.param2 + 1 : 1);
        k = 0;
        for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
          Status s = status_[c];
          if (s != Status::Success && s != Status::Failure) {
            Stk& st = stk(i, k);
            s = st.empty() ? startA(st, c) : driveA(st);
          }
          if (s == Status::Success) succ++;
          else if (s == Status::Failure) fail++;
        }
        if (succ >= need_s || fail >= need_f) {
          for (uint32_t j = 0; j < k; j++) halt_stackA(stk(i, j));
          reset_subtree(i);
          return succ >= need_s ? Status::Success : Status::Failure;
        }
        return Status::Running;
      }
      default: throw Error("not a super node");
    }
  }
  void super_halt(uint32_t i) {
    const Node& n = nodes_[i];
    if (n.kind == Kind::Timeout) halt_stackA(stk(i, 0));
    else if (is_reactive(i)) { halt_stackA(stk(i, ract_[i])); cursor_[i] = 0; }
    else {
      uint32_t k = 0;
      for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) halt_stackA(stk(i, k));
    }
  }

  // ---------------------------------------------------------------- Strand
  struct Strand { Stk v; Stk seg; };
  bool is_head(uint32_t i) const { return is_reactive(i) || nodes_[i].kind == Kind::Timeout; }
  void bpush(Strand& S, uint32_t c) {
    S.v.push_back(c);
    set(c, Status::Running);
    if (is_head(c)) S.seg.push_back((uint32_t)S.v.size() - 1);
    fresh_[c] = 1;
  }
  uint32_t bpop(Strand& S, Status s) {
    uint32_t t = S.v.back();
    S.v.pop_back();
    if (!S.seg.empty() && S.seg.back() == S.v.size()) S.seg.pop_back();
    set(t, s);
    return t;
  }
  Res applyB(Strand& S, Act a) {
    for (;;) {
      if (a.t == 0) {
        uint32_t c = a.c;
        bpush(S, c);
        if (is_pass(c)) { a = pt_enter(c); continue; }
        if (nodes_[c].kind == Kind::Timeout) {
          deadline_[c] = ctx_.now() + std::chrono::milliseconds(nodes_[c].param);
          a = a_push(first_child(c));
          continue;
        }
        if (is_reactive(c)) {
          cursor_[c] = 0;
          dirty_[c] = 0;
          Res r = reactive_scanB(c, S, first_child(c));
          if (r.r == R::Running) return r;
          a = a_done(r.s);
          continue;
        }
        return { R::Exec, Status::Idle };
      }
      if (a.t == 1) return { R::Running, Status::Running };
      uint32_t t = bpop(S, a.s);
      if (S.v.empty()) return { R::Done, a.s };
      uint32_t p = S.v.back();
      if (is_pass(p)) {
        a = pt_child_done(p, t, a.s);
      } else if (nodes_[p].kind == Kind::Timeout) {
        a = a_done(a.s);
      } else {  // reactive head: its running child finished
        cursor_[p] = 0;
        if (a.s == stop_of(nodes_[p].kind)) { a = a_done(a.s); continue; }
        Res r = reactive_scanB(p, S, next_sibling(t));
        if (r.r == R::Running) return r;
        a = a_done(r.s);
      }
    }
  }
  // evaluate child c of reactive head H from scratch; on Running its path is
  // appended to S (whose top must be H)
  Status fresh_evalB(uint32_t H, Strand& S, uint32_t c) {
    if (is_leaf(c)) {
      Status s = exec_leaf(nodes_[c].leaf);
      set(c, s);
      if (s == Status::Running) { S.v.push_back(c); cursor_[H] = c; }
      return s;
    }
    Strand& X = strands_[rscr_[H]];
    X.v.clear();
    X.seg.clear();
    Status s = startB(X, c);
    if (s == Status::Running) {
      uint32_t base = (uint32_t)S.v.size();
      for (uint32_t v : X.v) S.v.push_back(v);
      for (uint32_t g : X.seg) S.seg.push_back(g + base);
      X.v.clear();
      X.seg.clear();
      cursor_[H] = c;
    }
    return s;
  }
  Res reactive_scanB(uint32_t H, Strand& S, uint32_t from) {
    Status stop = stop_of(nodes_[H].kind);
    for (uint32_t c = from; c < nodes_[H].end; c = next_sibling(c)) {
      Status s = fresh_evalB(H, S, c);
      if (s == Status::Running) return { R::Running, s };
      if (s == stop) return { R::Done, stop };
    }
    return { R::Done, cont_of(nodes_[H].kind) };
  }
  Status exec_loopB(Strand& S) {
    for (;;) {
      uint32_t t = S.v.back();
      Res r;
      if (is_pass(t)) {
        r = applyB(S, pt_resume(t));
      } else {
        Status s = is_leaf(t) ? exec_leaf(nodes_[t].leaf) : parallel_tickB(t);
        if (s == Status::Running) return s;
        r = applyB(S, a_done(s));
      }
      if (r.r == R::Running) return Status::Running;
      if (r.r == R::Done) return r.s;
    }
  }
  Status after_applyB(Strand& S, Res r) {
    if (r.r == R::Running) return Status::Running;
    if (r.r == R::Done) return r.s;
    return exec_loopB(S);
  }
  Status startB(Strand& S, uint32_t c) { return after_applyB(S, applyB(S, a_push(c))); }
  Status driveB(Strand& S) {
    for (size_t k = 0; k < S.seg.size(); k++) {
      uint32_t pos = S.seg[k];
      uint32_t H = S.v[pos];
      if (nodes_[H].kind == Kind::Timeout) {
        if (ctx_.now() >= deadline_[H]) {
          truncateB(S, pos + 1);
          return after_applyB(S, applyB(S, a_done(Status::Failure)));
        }
        continue;
      }
      Status stop = stop_of(nodes_[H].kind);
      uint32_t c = first_child(H);
      if (!dirty_[H] && cursor_[H] >= prefix_end_[H]) c = prefix_end_[H];
      dirty_[H] = 0;
      for (; c < cursor_[H]; c = next_sibling(c)) {
        if (is_leaf(c)) {
          Status s = exec_leaf(nodes_[c].leaf);
          set(c, s);
          if (s == Status::Running) {
            truncateB(S, pos + 1);
            S.v.push_back(c);
            cursor_[H] = c;
            return s;
          }
          if (s == stop) {
            truncateB(S, pos + 1);
            cursor_[H] = 0;
            return after_applyB(S, applyB(S, a_done(stop)));
          }
        } else {
          Strand& X = strands_[rscr_[H]];
          X.v.clear();
          X.seg.clear();
          Status s = startB(X, c);
          if (s == Status::Running) {
            truncateB(S, pos + 1);
            uint32_t base = (uint32_t)S.v.size();
            for (uint32_t v : X.v) S.v.push_back(v);
            for (uint32_t g : X.seg) S.seg.push_back(g + base);
            X.v.clear();
            X.seg.clear();
            cursor_[H] = c;
            return s;
          }
          if (s == stop) {
            truncateB(S, pos + 1);
            cursor_[H] = 0;
            return after_applyB(S, applyB(S, a_done(stop)));
          }
        }
      }
    }
    return exec_loopB(S);
  }
  void truncateB(Strand& S, size_t p) {
    while (S.v.size() > p) {
      uint32_t t = S.v.back();
      if (is_leaf(t)) leaves_[nodes_[t].leaf]->halt();
      else if (nodes_[t].kind == Kind::Parallel) {
        uint32_t k = 0;
        for (uint32_t c = first_child(t); c < nodes_[t].end; c = next_sibling(c), k++) {
          truncateB(strands_[pstr_[t] + k], 0);
          status_[c] = Status::Idle;  // completed branches restart on re-entry
        }
      } else cursor_[t] = 0;
      bpop(S, Status::Idle);
    }
  }
  Status parallel_tickB(uint32_t i) {
    const Node& n = nodes_[i];
    bool fresh = fresh_[i];
    fresh_[i] = 0;
    int total = 0, succ = 0, fail = 0;
    uint32_t k = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
      total++;
      if (fresh) { status_[c] = Status::Idle; strands_[pstr_[i] + k].v.clear(); strands_[pstr_[i] + k].seg.clear(); }
    }
    int need_s = n.param > 0 ? n.param : (n.param < 0 ? total + n.param + 1 : total);
    int need_f = n.param2 > 0 ? n.param2 : (n.param2 < 0 ? total + n.param2 + 1 : 1);
    k = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
      Status s = status_[c];
      if (s != Status::Success && s != Status::Failure) {
        Strand& S = strands_[pstr_[i] + k];
        s = S.v.empty() ? startB(S, c) : driveB(S);
      }
      if (s == Status::Success) succ++;
      else if (s == Status::Failure) fail++;
    }
    if (succ >= need_s || fail >= need_f) {
      for (uint32_t j = 0; j < k; j++) truncateB(strands_[pstr_[i] + j], 0);
      reset_subtree(i);
      return succ >= need_s ? Status::Success : Status::Failure;
    }
    return Status::Running;
  }


  // ---------------------------------------------------------------- Hybrid
  // Fresh subtrees are evaluated by the recursive exec(); when it returns
  // Running, the path is recorded (leaf first, while unwinding) into a strand.
  // Later ticks resume from the strand like the Strand engine.
  void seal(Strand& S, size_t base) {
    std::reverse(S.v.begin() + (long)base, S.v.end());
    for (size_t p = base; p < S.v.size(); p++)
      if (is_head(S.v[p])) S.seg.push_back((uint32_t)p);
  }
  Status startH(Strand& S, uint32_t c) {
    size_t base = S.v.size();
    Strand* save = rec_;
    rec_ = &S;
    Status s = exec(c);
    rec_ = save;
    if (s == Status::Running) seal(S, base);
    return s;
  }
  Res applyH(Strand& S, Act a) {
    for (;;) {
      uint32_t t;
      Status s;
      if (a.t == 0) {
        t = a.c;
        s = startH(S, t);
        if (s == Status::Running) return { R::Running, s };
        if (S.v.empty()) return { R::Done, s };
      } else if (a.t == 1) {
        return { R::Running, Status::Running };
      } else {
        t = bpop(S, a.s);
        s = a.s;
        if (S.v.empty()) return { R::Done, s };
      }
      uint32_t p = S.v.back();
      if (is_pass(p)) {
        a = pt_child_done(p, t, s);
      } else if (nodes_[p].kind == Kind::Timeout) {
        a = a_done(s);
      } else {  // reactive head: its running child finished
        cursor_[p] = 0;
        Status stop = stop_of(nodes_[p].kind);
        if (s == stop) { a = a_done(s); continue; }
        a = a_done(cont_of(nodes_[p].kind));
        for (uint32_t c = next_sibling(t); c < nodes_[p].end; c = next_sibling(c)) {
          Status cs = startH(S, c);
          if (cs == Status::Running) { cursor_[p] = c; return { R::Running, cs }; }
          if (cs == stop) { a = a_done(stop); break; }
        }
      }
    }
  }
  Status after_applyH(Strand&, Res r) {
    if (r.r == R::Running) return Status::Running;
    return r.s;
  }
  Status exec_loopH(Strand& S) {
    for (;;) {
      uint32_t t = S.v.back();
      Res r;
      if (is_pass(t)) {
        r = applyH(S, pt_resume(t));
      } else {
        Status s = is_leaf(t) ? exec_leaf(nodes_[t].leaf) : parallel_tickH(t);
        if (s == Status::Running) return s;
        r = applyH(S, a_done(s));
      }
      if (r.r == R::Running) return Status::Running;
      if (r.r == R::Done) return r.s;
    }
  }
  Status driveH(Strand& S) {
    for (size_t k = 0; k < S.seg.size(); k++) {
      uint32_t pos = S.seg[k];
      uint32_t H = S.v[pos];
      if (nodes_[H].kind == Kind::Timeout) {
        if (ctx_.now() >= deadline_[H]) {
          truncateB(S, pos + 1);
          return after_applyH(S, applyH(S, a_done(Status::Failure)));
        }
        continue;
      }
      Status stop = stop_of(nodes_[H].kind);
      uint32_t c = first_child(H);
      if (!dirty_[H] && cursor_[H] >= prefix_end_[H]) c = prefix_end_[H];
      dirty_[H] = 0;
      for (; c < cursor_[H]; c = next_sibling(c)) {
        Strand& X = strands_[rscr_[H]];
        X.v.clear();
        X.seg.clear();
        Status s = is_leaf(c) ? exec(c) : startH(X, c);
        if (s == Status::Running) {
          truncateB(S, pos + 1);
          uint32_t base = (uint32_t)S.v.size();
          if (is_leaf(c)) S.v.push_back(c);
          for (uint32_t v : X.v) S.v.push_back(v);
          for (uint32_t g : X.seg) S.seg.push_back(g + base);
          X.v.clear();
          X.seg.clear();
          cursor_[H] = c;
          return s;
        }
        if (s == stop) {
          truncateB(S, pos + 1);
          cursor_[H] = 0;
          return after_applyH(S, applyH(S, a_done(stop)));
        }
      }
    }
    return exec_loopH(S);
  }
  Status parallel_tickH(uint32_t i) {
    const Node& n = nodes_[i];
    int total = 0, succ = 0, fail = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c)) total++;
    int need_s = n.param > 0 ? n.param : (n.param < 0 ? total + n.param + 1 : total);
    int need_f = n.param2 > 0 ? n.param2 : (n.param2 < 0 ? total + n.param2 + 1 : 1);
    uint32_t k = 0;
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c), k++) {
      Status s = status_[c];
      if (s != Status::Success && s != Status::Failure) {
        Strand& S = strands_[pstr_[i] + k];
        s = S.v.empty() ? startH(S, c) : driveH(S);
      }
      if (s == Status::Success) succ++;
      else if (s == Status::Failure) fail++;
    }
    if (succ >= need_s || fail >= need_f) {
      for (uint32_t j = 0; j < k; j++) truncateB(strands_[pstr_[i] + j], 0);
      reset_subtree(i);
      return succ >= need_s ? Status::Success : Status::Failure;
    }
    return Status::Running;
  }

  void prepare_engines() {
    const size_t N = nodes_.size();
    uint32_t maxd = 0;  // longest root-to-leaf chain (upper bound for any stack)
    {
      std::vector<uint32_t> depth(N, 1);
      for (uint32_t i = 0; i < N; i++)
        for (uint32_t c = first_child(i); c < nodes_[i].end; c = next_sibling(c)) depth[c] = depth[i] + 1;
      for (auto d : depth) maxd = std::max(maxd, d);
    }
    fresh_.assign(N, 0);
    ract_.assign(N, 0);
    stk_off_.assign(N, 0);
    rscr_.assign(N, 0);
    pstr_.assign(N, 0);
    size_t nst = 1, nstr = 1;  // [0] = root stack / root strand
    for (uint32_t i = 0; i < N; i++) {
      uint32_t kids = 0;
      for (uint32_t c = first_child(i); c < nodes_[i].end; c = next_sibling(c)) kids++;
      Kind k = nodes_[i].kind;
      if (k == Kind::Timeout) { stk_off_[i] = (uint32_t)nst; nst += 1; }
      else if (k == Kind::ReactiveSequence || k == Kind::ReactiveFallback) {
        stk_off_[i] = (uint32_t)nst; nst += 2;
        rscr_[i] = (uint32_t)nstr; nstr += 1;
      } else if (k == Kind::Parallel) {
        stk_off_[i] = (uint32_t)nst; nst += kids;
        pstr_[i] = (uint32_t)nstr; nstr += kids;
      }
    }
    stks_.assign(nst, {});
    for (auto& s : stks_) s.reserve(maxd);
    strands_.assign(nstr, {});
    for (auto& s : strands_) { s.v.reserve(maxd); s.seg.reserve(maxd); }
  }
  Status tick_engine() {
    if (engine_ == Engine::Hybrid) {
      Strand& root = strands_[0];
      return root.v.empty() ? startH(root, 0) : driveH(root);
    }
    if (engine_ == Engine::SuperNode) {
      Stk& root = stks_[0];
      return root.empty() ? startA(root, 0) : driveA(root);
    }
    Strand& root = strands_[0];
    return root.v.empty() ? startB(root, 0) : driveB(root);
  }
  void halt_engine() {
    if (engine_ == Engine::SuperNode) halt_stackA(stks_[0]);
    else truncateB(strands_[0], 0);
  }

  Engine engine_ = default_engine;
  std::vector<uint8_t> fresh_, ract_;
  std::vector<uint32_t> stk_off_, rscr_, pstr_;
  std::vector<Stk> stks_;
  std::vector<Strand> strands_;
  Strand* rec_ = nullptr;

  std::shared_ptr<Blackboard> bb_;
  std::vector<Node> nodes_;
  std::vector<std::string> names_;
  std::vector<std::unique_ptr<Leaf>> leaves_;
  std::vector<Status> status_;
  std::vector<uint32_t> cursor_;
  std::vector<int64_t> loop_count_;  // Repeat / Retry: completed cycles
  std::vector<uint8_t> delay_done_;  // Delay: wait finished, child is running
  std::vector<Clock::time_point> deadline_;
  // memoization of pure leaves
  std::vector<uint8_t> memo_valid_;
  std::vector<Status> memo_status_;
  std::vector<uint32_t> memo_off_;
  std::vector<uint32_t> memo_seen_;
  std::vector<uint8_t> dirty_;
  std::vector<std::pair<SlotBase*, uint8_t*>> registered_;
  std::vector<uint32_t> prefix_end_;
  std::vector<uint32_t> stack_;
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
