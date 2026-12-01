// kodama vs BehaviorTree.CPP — same scenarios, same machine, same binary
#include <behaviortree_cpp/bt_factory.h>
#include <kodama/kodama.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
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

volatile long long g_sink = 0;

// ---------------- BT.CPP nodes
namespace bt {
using namespace BT;
struct Noop : SyncActionNode { using SyncActionNode::SyncActionNode; static PortsList providedPorts() { return {}; } NodeStatus tick() override { g_sink = g_sink + 1; return NodeStatus::SUCCESS; } };
struct Running : StatefulActionNode { using StatefulActionNode::StatefulActionNode; static PortsList providedPorts() { return {}; }
  NodeStatus onStart() override { return NodeStatus::RUNNING; } NodeStatus onRunning() override { return NodeStatus::RUNNING; } void onHalted() override {} };
struct IsPositive : ConditionNode { using ConditionNode::ConditionNode; static PortsList providedPorts() { return { InputPort<int>("x") }; }
  NodeStatus tick() override { return getInput<int>("x").value() > 0 ? NodeStatus::SUCCESS : NodeStatus::FAILURE; } };
struct ReadInt : SyncActionNode { using SyncActionNode::SyncActionNode; static PortsList providedPorts() { return { InputPort<int>("in") }; }
  NodeStatus tick() override { g_sink += getInput<int>("in").value(); return NodeStatus::SUCCESS; } };
BehaviorTreeFactory& F() {
  static BehaviorTreeFactory f; static bool i = false;
  if (!i) { f.registerNodeType<Noop>("Noop"); f.registerNodeType<Running>("Running"); f.registerNodeType<IsPositive>("IsPositive"); f.registerNodeType<ReadInt>("ReadInt"); i = true; }
  return f;
}
}  // namespace bt

// ---------------- kodama nodes
namespace kd {
using namespace kodama;
struct Noop : Leaf { Noop(Binder&) {} Status tick(Ctx&) override { g_sink = g_sink + 1; return Status::Success; } };
struct Running : Leaf { Running(Binder&) {} Status tick(Ctx&) override { return Status::Running; } };
struct IsPositive : Leaf { In<int> x; bool p;
  IsPositive(Binder& b, bool pure) : x(b.in<int>("x")), p(pure) { b.set_pure(pure); }
  Status tick(Ctx&) override { return *x > 0 ? Status::Success : Status::Failure; } };
struct ReadInt : Leaf { In<int> in; ReadInt(Binder& b) : in(b.in<int>("in")) {} Status tick(Ctx&) override { g_sink += *in; return Status::Success; } };
Registry& R() {
  static Registry r; static bool i = false;
  if (!i) {
    r.add<Noop>("Noop"); r.add<Running>("Running"); r.add<ReadInt>("ReadInt");
    r.add("IsPositive", [](Binder& b) { return std::make_unique<IsPositive>(b, true); });
    r.add("IsPositiveImpure", [](Binder& b) { return std::make_unique<IsPositive>(b, false); });
    i = true;
  }
  return r;
}
}  // namespace rb


// builder + instance in one object, to keep the scenarios below short
struct KTree {
  explicit KTree(const kodama::Registry& r) : reg(r) {}
  void begin(kodama::Kind k, int32_t p = 0, int32_t p2 = 0) { b.begin(k, p, p2); }
  void end() { b.end(); }
  void leaf(const kodama::Registry&, const std::string& type, kodama::Attrs attrs) { b.leaf(type, std::move(attrs)); }
  void finalize() { t = std::make_unique<kodama::Tree>(b.build(), reg, bb); }
  kodama::Status tick() { return t->tick(); }
  kodama::Blackboard& blackboard() { return *bb; }
  size_t size() const { return t->size(); }
  const kodama::Registry& reg;
  kodama::TreeBuilder b;
  std::shared_ptr<kodama::Blackboard> bb = std::make_shared<kodama::Blackboard>();
  std::unique_ptr<kodama::Tree> t;
};

// ---------------- measurement
struct M { double ns, allocs; };
template <class F> M measure(F&& f) {
  for (int i = 0; i < 100; i++) f();
  long it = 1;
  for (;;) { auto t0 = std::chrono::steady_clock::now(); for (long i = 0; i < it; i++) f();
    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (dt > 0.02) { it = std::max(1L, (long)(it * 0.15 / dt)); break; } it *= 4; }
  std::vector<double> v; long long a0 = g_allocs;
  for (int r = 0; r < 5; r++) { auto t0 = std::chrono::steady_clock::now(); for (long i = 0; i < it; i++) f();
    v.push_back(std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / it); }
  std::sort(v.begin(), v.end());
  return { v[2], double(g_allocs - a0) / (5.0 * it) };
}
static std::string rep(const std::string& s, int n) { std::string o; while (n--) o += s; return o; }
static std::string wrap(const std::string& b) { return "<root BTCPP_format=\"4\" main_tree_to_execute=\"M\"><BehaviorTree ID=\"M\">" + b + "</BehaviorTree></root>"; }
static void row(const char* g, const std::string& l, int n, M a, M b) {
  std::printf("%s,%s,%d,%.1f,%.2f,%.1f,%.2f,%.1fx\n", g, l.c_str(), n, a.ns, a.allocs, b.ns, b.allocs, a.ns / b.ns);
  std::fflush(stdout);
}

// ---------------- "typical robot" tree, built identically in both
// ReactiveFallback
//   ReactiveSequence: [IsPositive{e0}..{e9}] -> Running        (emergency branch; e* all <=0 -> fails at first)
//   ReactiveSequence: [IsPositive{c0}..{c19}] -> Sequence(Noop x30, Running)   (main task, conditions all true)
//   Running                                                     (idle)
// + a 'sensor' that changes one condition input every k ticks
template <class Begin, class End, class Leaf>
void build_sample_tree(Begin begin, End end, Leaf leaf) {
  begin("ReactiveFallback");
    begin("ReactiveSequence");
      for (int i = 0; i < 10; i++) leaf("IsPositive", "x", "{e" + std::to_string(i) + "}");
      leaf("Running", "", "");
    end();
    begin("ReactiveSequence");
      for (int i = 0; i < 20; i++) leaf("IsPositive", "x", "{c" + std::to_string(i) + "}");
      begin("Sequence");
        for (int i = 0; i < 30; i++) leaf("ReadInt", "in", "{c" + std::to_string(i % 20) + "}");
        leaf("Running", "", "");
      end();
    end();
    leaf("Running", "", "");
  end();
}

int main() {
  auto& F = bt::F();
  auto& R = kd::R();
  std::printf("group,label,n,btcpp_ns,btcpp_allocs,kodama_ns,kodama_allocs,speedup\n");

  for (int n : { 1, 16, 256, 1024 }) {
    auto a = F.createTreeFromText(wrap("<Sequence>" + rep("<Noop/>", n) + "</Sequence>"));
    KTree b(R); b.begin(kodama::Kind::Sequence); for (int i = 0; i < n; i++) b.leaf(R, "Noop", {}); b.end(); b.finalize();
    row("width", "Sequence+Noop", n, measure([&] { a.tickExactlyOnce(); }), measure([&] { b.tick(); }));
  }
  for (int d : { 1, 16, 64, 200 }) {
    auto a = F.createTreeFromText(wrap(rep("<Sequence>", d) + "<Noop/>" + rep("</Sequence>", d)));
    KTree b(R); for (int i = 0; i < d; i++) b.begin(kodama::Kind::Sequence); b.leaf(R, "Noop", {}); for (int i = 0; i < d; i++) b.end(); b.finalize();
    row("depth", "nested_Sequence", d, measure([&] { a.tickExactlyOnce(); }), measure([&] { b.tick(); }));
  }
  for (int d : { 1, 64, 200 }) {
    auto a = F.createTreeFromText(wrap(rep("<Sequence>", d) + "<Running/>" + rep("</Sequence>", d)));
    KTree b(R); for (int i = 0; i < d; i++) b.begin(kodama::Kind::Sequence); b.leaf(R, "Running", {}); for (int i = 0; i < d; i++) b.end(); b.finalize();
    a.tickExactlyOnce(); b.tick();
    row("depth_running", "nested_Sequence_RUNNING", d, measure([&] { a.tickExactlyOnce(); }), measure([&] { b.tick(); }));
  }
  for (int n : { 1, 16, 64, 256 }) {
    for (auto [ctl, kind] : { std::pair{ std::string("Sequence"), kodama::Kind::Sequence }, std::pair{ std::string("ReactiveSequence"), kodama::Kind::ReactiveSequence } }) {
      for (bool pure : { true, false }) {
        if (ctl == "Sequence" && !pure) continue;
        auto bbA = BT::Blackboard::create(); bbA->set("x", 1);
        auto a = F.createTreeFromText(wrap("<" + ctl + ">" + rep("<IsPositive x=\"{x}\"/>", n) + "<Running/></" + ctl + ">"), bbA);
        KTree b(R); b.blackboard().set("x", 1);
        b.begin(kind); for (int i = 0; i < n; i++) b.leaf(R, pure ? "IsPositive" : "IsPositiveImpure", { { "x", "{x}" } }); b.leaf(R, "Running", {}); b.end(); b.finalize();
        a.tickExactlyOnce(); b.tick();
        row("running_conds", ctl + (ctl == "Sequence" ? "" : pure ? "(pure_memo)" : "(impure)"), n,
            measure([&] { a.tickExactlyOnce(); }), measure([&] { b.tick(); }));
      }
    }
  }
  {
    auto bbA = BT::Blackboard::create(); bbA->set("k", 42);
    auto a1 = F.createTreeFromText(wrap("<ReadInt in=\"{k}\"/>"), bbA);
    auto a2 = F.createTreeFromText(wrap("<ReadInt in=\"42\"/>"));
    auto a0 = F.createTreeFromText(wrap("<Noop/>"));
    KTree b1(R); b1.blackboard().set("k", 42); b1.leaf(R, "ReadInt", { { "in", "{k}" } }); b1.finalize();
    KTree b2(R); b2.leaf(R, "ReadInt", { { "in", "42" } }); b2.finalize();
    KTree b0(R); b0.leaf(R, "Noop", {}); b0.finalize();
    row("leaf", "Noop", 1, measure([&] { a0.tickExactlyOnce(); }), measure([&] { b0.tick(); }));
    row("leaf", "ReadInt {k}", 1, measure([&] { a1.tickExactlyOnce(); }), measure([&] { b1.tick(); }));
    row("leaf", "ReadInt literal", 1, measure([&] { a2.tickExactlyOnce(); }), measure([&] { b2.tick(); }));
  }
  {
    auto a = F.createTreeFromText(wrap("<Timeout msec=\"100000\"><Noop/></Timeout>"));
    KTree b(R); b.begin(kodama::Kind::Timeout, 100000); b.leaf(R, "Noop", {}); b.end(); b.finalize();
    row("leaf", "Timeout(Noop)", 1, measure([&] { a.tickExactlyOnce(); }), measure([&] { b.tick(); }));
  }

  // ---------------- typical robot tree: per-tick latency distribution
  {
    // BT.CPP
    std::string xml;
    auto bbA = BT::Blackboard::create();
    for (int i = 0; i < 10; i++) bbA->set("e" + std::to_string(i), 0);
    for (int i = 0; i < 20; i++) bbA->set("c" + std::to_string(i), 1);
    build_sample_tree([&](const char* k) { xml += std::string("<") + k + ">"; },
                  [&] {},  // closed below via stack
                  [&](const char*, const std::string&, const std::string&) {});
    // build XML with explicit stack
    xml.clear();
    std::vector<std::string> st;
    build_sample_tree([&](const char* k) { xml += std::string("<") + k + ">"; st.push_back(k); },
                  [&] { xml += "</" + st.back() + ">"; st.pop_back(); },
                  [&](const char* id, const std::string& port, const std::string& val) {
                    xml += std::string("<") + id + (port.empty() ? "" : " " + port + "=\"" + val + "\"") + "/>"; });
    auto a = F.createTreeFromText(wrap(xml), bbA);
    KTree b(R);
    for (int i = 0; i < 10; i++) b.blackboard().set("e" + std::to_string(i), 0);
    for (int i = 0; i < 20; i++) b.blackboard().set("c" + std::to_string(i), 1);
    build_sample_tree([&](const char* k) {
                    std::string s = k;
                    b.begin(s == "ReactiveFallback" ? kodama::Kind::ReactiveFallback : s == "ReactiveSequence" ? kodama::Kind::ReactiveSequence : kodama::Kind::Sequence); },
                  [&] { b.end(); },
                  [&](const char* id, const std::string& port, const std::string& val) {
                    if (port.empty()) b.leaf(R, id, {}); else b.leaf(R, id, { { port, val } }); });
    b.finalize();
    

    struct Dist { double mean, p50, p99, p999, max, allocs; };
    auto dist = [&](auto&& tickf, auto&& sensorf) -> Dist {
      const int N = 200000;
      std::vector<double> v; v.reserve(N);
      long long a0 = g_allocs;
      for (int i = 0; i < 2000; i++) { tickf(); }
      for (int i = 0; i < N; i++) {
        if (i % 10 == 0) sensorf(i);  // a sensor value changes every 10 ticks
        auto t0 = std::chrono::steady_clock::now();
        tickf();
        v.push_back(std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count());
      }
      double al = double(g_allocs - a0) / N;
      std::sort(v.begin(), v.end());
      auto q = [&](double p) { return v[std::min<size_t>(v.size() - 1, size_t(p * v.size()))]; };
      double mean = 0; for (double x : v) mean += x; mean /= v.size();
      return { mean, q(0.5), q(0.99), q(0.999), v.back(), al };
    };
    std::vector<std::string> keys; for (int i = 0; i < 20; i++) keys.push_back("c" + std::to_string(i));
    std::vector<kodama::Slot<int>*> slots; for (auto& k : keys) slots.push_back(b.blackboard().slot<int>(k));
    Dist da = dist([&] { a.tickExactlyOnce(); }, [&](int i) { bbA->set(keys[i / 10 % 20], 1 + (i / 10) % 2); });
    Dist db = dist([&] { b.tick(); }, [&](int i) { auto* sl = slots[i / 10 % 20]; sl->value = 1 + (i / 10) % 2; sl->bump(); });
    const int nn = (int)b.size();
    row("tree_latency", "mean", nn, M{ da.mean, da.allocs }, M{ db.mean, db.allocs });
    row("tree_latency", "p50", nn, M{ da.p50, da.allocs }, M{ db.p50, db.allocs });
    row("tree_latency", "p99", nn, M{ da.p99, da.allocs }, M{ db.p99, db.allocs });
    row("tree_latency", "p99.9", nn, M{ da.p999, da.allocs }, M{ db.p999, db.allocs });
    row("tree_latency", "max", nn, M{ da.max, da.allocs }, M{ db.max, db.allocs });
  }
  return 0;
}
