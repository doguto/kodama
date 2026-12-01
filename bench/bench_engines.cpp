// Compare kodama execution engines (Recursive / SuperNode / Strand)
#include <kodama/kodama.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <string>
#include <vector>

static std::atomic<long long> g_allocs{0};
void* operator new(std::size_t n) { g_allocs.fetch_add(1, std::memory_order_relaxed); if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[](std::size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

using namespace kodama;
volatile long long g_sink = 0;

struct Noop : Leaf { Noop(Binder&) {} Status tick(Ctx&) override { g_sink = g_sink + 1; return Status::Success; } };
struct Running : Leaf { Running(Binder&) {} Status tick(Ctx&) override { return Status::Running; } };
// Running for `n` ticks, then Success
struct Work : Leaf { In<int> n; int k = 0;
  Work(Binder& b) : n(b.in<int>("n", 2)) {}
  Status tick(Ctx&) override { if (++k < *n) return Status::Running; k = 0; return Status::Success; }
  void halt() override { k = 0; } };
struct Guard : Leaf { In<int> x; Guard(Binder& b) : x(b.in<int>("x")) { b.set_pure(); }
  Status tick(Ctx&) override { return *x > 0 ? Status::Success : Status::Failure; } };

Registry& R() {
  static Registry r; static bool i = false;
  if (!i) { r.add<Noop>("Noop"); r.add<Running>("Running"); r.add<Work>("Work"); r.add<Guard>("Guard"); i = true; }
  return r;
}

struct M { double ns, allocs; };
template <class F> M measure(F&& f) {
  for (int i = 0; i < 200; i++) f();
  long it = 1;
  for (;;) { auto t0 = std::chrono::steady_clock::now(); for (long i = 0; i < it; i++) f();
    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (dt > 0.02) { it = std::max(1L, (long)(it * 0.12 / dt)); break; } it *= 4; }
  std::vector<double> v; long long a0 = g_allocs;
  for (int r = 0; r < 7; r++) { auto t0 = std::chrono::steady_clock::now(); for (long i = 0; i < it; i++) f();
    v.push_back(std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / it); }
  std::sort(v.begin(), v.end());
  return { v[3], double(g_allocs - a0) / (7.0 * it) };
}

using Build = std::function<void(Tree&)>;
// per-tick hook factory: called once per tree after finalize (look up slots there, not in the timed loop)
using PerTick = std::function<std::function<void(long)>(Tree&)>;

static void bench(const char* group, const std::string& label, int n, Build build, PerTick per = nullptr) {
  const Engine es[] = { Engine::Recursive, Engine::SuperNode, Engine::Strand, Engine::Hybrid };
  M m[4];
  size_t nodes = 0;
  for (int e = 0; e < 4; e++) {
    Tree t;
    t.set_engine(es[e]);
    build(t);
    t.finalize();
    nodes = t.size();
    long k = 0;
    if (per) { auto hook = per(t); m[e] = measure([&] { hook(k++); t.tick(); }); }
    else m[e] = measure([&] { t.tick(); });
  }
  std::printf("%s,%s,%d,%zu,%.1f,%.1f,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f\n", group, label.c_str(), n, nodes, m[0].ns, m[1].ns,
              m[2].ns, m[3].ns, m[0].allocs, m[1].allocs, m[2].allocs, m[3].allocs);
  std::fflush(stdout);
}

static void chain(Tree& t, int depth, const std::function<void(Tree&)>& leaf, int every = 0, Kind special = Kind::Sequence,
                  const char* guard_key = nullptr) {
  for (int d = 0; d < depth; d++) {
    if (every && d % every == 0) {
      if (special == Kind::Timeout) t.begin(Kind::Timeout, 1000000000);
      else {
        t.begin(special);
        t.leaf(R(), "Guard", { { "x", std::string("{") + guard_key + std::to_string(d / every) + "}" } });
      }
    } else {
      t.begin(Kind::Sequence);
    }
  }
  leaf(t);
  for (int d = 0; d < depth; d++) t.end();
}

int main() {
  auto& reg = R();
  auto running = [&](Tree& t) { t.leaf(reg, "Running", {}); };
  std::printf("group,case,n,nodes,recursive_ns,supernode_ns,strand_ns,hybrid_ns,recursive_allocs,supernode_allocs,strand_allocs,hybrid_allocs\n");

  // 1. every node completes every tick (no running state to resume)
  for (int n : { 16, 256, 1024 })
    bench("width_instant", "Sequence+Noop", n, [&](Tree& t) {
      t.begin(Kind::Sequence); for (int i = 0; i < n; i++) t.leaf(reg, "Noop", {}); t.end(); });
  for (int d : { 16, 64, 200 })
    bench("depth_instant", "nested_Sequence+Noop", d, [&](Tree& t) {
      chain(t, d, [&](Tree& u) { u.leaf(reg, "Noop", {}); }); });

  // 2. long-running leaf at the bottom of a chain
  for (int d : { 1, 16, 64, 200 })
    bench("depth_running", "nested_Sequence+Running", d, [&](Tree& t) { chain(t, d, running); });

  // 3. checkpoints on the path (Timeout / Reactive with unchanged guards)
  for (int every : { 50, 10, 2 }) {
    bench("checkpoints_timeout", "depth200_Timeout_every", every, [&](Tree& t) {
      chain(t, 200, running, every, Kind::Timeout); });
    bench("checkpoints_reactive", "depth200_Reactive_every", every, [&](Tree& t) {
      for (int i = 0; i < 200 / every + 1; i++) t.blackboard().set("g" + std::to_string(i), 1);
      chain(t, 200, running, every, Kind::ReactiveSequence, "g"); });
  }

  // 4. reactive whose middle guard input is written every tick (value unchanged): guards re-evaluated every tick
  for (int every : { 50, 10 }) {
    bench("checkpoints_reactive_dirty", "depth200_Reactive_every", every, [&](Tree& t) {
      for (int i = 0; i < 200 / every + 1; i++) t.blackboard().set("g" + std::to_string(i), 1);
      chain(t, 200, running, every, Kind::ReactiveSequence, "g"); },
      [&](Tree& t) { auto* s = t.blackboard().slot<int>("g" + std::to_string(200 / every / 2));
        return std::function<void(long)>([s](long) { s->value = 1; s->bump(); }); });
  }

  // 5. Parallel: P branches, each a running chain of depth D
  for (auto [p, d] : { std::pair{ 2, 50 }, std::pair{ 8, 25 }, std::pair{ 32, 10 } })
    bench("parallel_running", "Parallel_branches_x_depth" + std::to_string(d), p, [&](Tree& t) {
      t.begin(Kind::Parallel, -1, 1);
      for (int i = 0; i < p; i++) chain(t, d, running);
      t.end(); });

  // 6. transition-heavy: a Sequence of N actions, each Running for 2 ticks then Success
  for (int n : { 4, 32 })
    bench("transitions", "Sequence_of_Work(2ticks)_depth20", n, [&](Tree& t) {
      for (int i = 0; i < 20; i++) t.begin(Kind::Sequence);
      t.begin(Kind::Sequence);
      for (int i = 0; i < n; i++) t.leaf(reg, "Work", { { "n", "2" } });
      t.end();
      for (int i = 0; i < 20; i++) t.end(); });

  // 7. typical robot tree (same shape as bench_compare): guards + a 30-step task + idle
  bench("typical", "robot_tree_sensor_every10", 67, [&](Tree& t) {
      for (int i = 0; i < 10; i++) t.blackboard().set("e" + std::to_string(i), 0);
      for (int i = 0; i < 20; i++) t.blackboard().set("c" + std::to_string(i), 1);
      t.begin(Kind::ReactiveFallback);
        t.begin(Kind::ReactiveSequence);
          for (int i = 0; i < 10; i++) t.leaf(reg, "Guard", { { "x", "{e" + std::to_string(i) + "}" } });
          t.leaf(reg, "Running", {});
        t.end();
        t.begin(Kind::ReactiveSequence);
          for (int i = 0; i < 20; i++) t.leaf(reg, "Guard", { { "x", "{c" + std::to_string(i) + "}" } });
          t.begin(Kind::Sequence);
            for (int i = 0; i < 30; i++) t.leaf(reg, "Noop", {});
            t.leaf(reg, "Running", {});
          t.end();
        t.end();
        t.leaf(reg, "Running", {});
      t.end(); },
      [&](Tree& t) {
        std::vector<Slot<int>*> c;
        for (int i = 0; i < 20; i++) c.push_back(t.blackboard().slot<int>("c" + std::to_string(i)));
        return std::function<void(long)>([c](long k) {
          if (k % 10 == 0) { auto* s = c[k / 10 % 20]; s->value = 1 + (k / 10) % 2; s->bump(); } }); });

  // 8. loop-heavy instant work: Repeat 100 x Sequence of 3 Noops
  bench("loop_instant", "Repeat100_Seq3", 100, [&](Tree& t) {
      t.begin(Kind::Repeat, 100); t.begin(Kind::Sequence);
      for (int i = 0; i < 3; i++) t.leaf(reg, "Noop", {});
      t.end(); t.end(); });
  return 0;
}
