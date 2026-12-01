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
    Status s = exec(0);
    if (s != Status::Running) reset_completed();
    return s;
  }
  void halt() { halt_node(0); }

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
    for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c)) {
      Status s = status_[c];
      if (s != Status::Success && s != Status::Failure) s = exec(c);
      if (s == Status::Success) succ++;
      else if (s == Status::Failure) fail++;
      else running = true;
    }
    if (succ >= need_s || fail >= need_f) {
      for (uint32_t c = first_child(i); c < n.end; c = next_sibling(c)) halt_node(c);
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
