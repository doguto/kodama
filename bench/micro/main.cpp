// kodama 単体のマイクロベンチ（BT.CPP なしで動く）。
//   bench_micro                 : 全ケースを壁時計で計測（31 試行の中央値・最小・四分位）
//   bench_micro <case>          : 1ケースだけ壁時計で計測
//   bench_micro --list          : ケース名の一覧
//   bench_micro --ir <case> <N> : callgrind 用。<case> を定常状態まで回してから N tick の区間だけ命令数を集計する
#include <kodama/kodama.hpp>

#if __has_include(<valgrind/callgrind.h>)
#include <valgrind/callgrind.h>
#else
#define CALLGRIND_TOGGLE_COLLECT
#endif

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace kodama;

static volatile int64_t sink = 0;

struct Noop : Action {
  Status on_tick() override {
    sink = sink + 1;
    return Status::Success;
  }
};
struct Fail : Action {
  Status on_tick() override {
    sink = sink + 1;
    return Status::Failure;
  }
};
struct RunningLeaf : Action {
  Status on_tick() override { return Status::Running; }
};
struct Counter : Action {
  In<int64_t> limit{this, "limit"};
  int64_t count = 0;
  void on_start() override { count = 0; }
  Status on_tick() override { return ++count >= *limit ? Status::Success : Status::Running; }
};
struct ReadInteger : Action {
  In<int64_t> in{this, "in"};
  Status on_tick() override {
    sink = sink + *in;
    return Status::Success;
  }
};
struct WriteInteger : Action {
  Out<int64_t> out{this, "out"};
  int64_t count = 0;
  Status on_tick() override {
    out.set(++count);
    return Status::Success;
  }
};
struct IsPositive : Condition {
  // 結果がポートの入力だけで決まる印。docs/performance_proposals.md の提案 B1 で使う（今の kodama は読まない）
  static constexpr bool pure = true;
  In<int64_t> value{this, "x"};
  bool evaluate() override { return *value > 0; }
};
struct Alternate : Condition {
  bool holds = false;
  bool evaluate() override { return holds = !holds; }
};

static const TreeBuilder& tree_builder() {
  static TreeBuilder b = [] {
    TreeBuilder b;
    b.register_node<Noop>("Noop");
    b.register_node<Fail>("Fail");
    b.register_node<RunningLeaf>("Running");
    b.register_node<Counter>("Counter");
    b.register_node<ReadInteger>("ReadInteger");
    b.register_node<WriteInteger>("WriteInteger");
    b.register_condition<IsPositive>("IsPositive");
    b.register_condition<Alternate>("Alternate");
    return b;
  }();
  return b;
}

static std::string repeat(const std::string& s, int n, const std::string& sep = "") {
  std::string out;
  for (int i = 0; i < n; i++) out += (i ? sep : "") + s;
  return out;
}

static std::string nest(const std::string& open, const std::string& close, int n, const std::string& leaf) {
  return repeat(open, n) + leaf + repeat(close, n);
}

static std::string doc(const std::string& vars, const std::string& body) {
  return "<Kodama><Tree id=\"T\">" + vars + body + "</Tree></Kodama>";
}

static const std::string X = "<Variable name=\"x\" type=\"int\" initial_value=\"1\"/>";

struct Case {
  std::string name;
  std::string xml;
  bool optimize = true;
  // tick ごとに呼ぶ（センサの更新など）。tick 番号を受け取る
  std::function<std::function<void(uint64_t)>(Blackboard&)> make_sensor;
};

static std::vector<Case> cases() {
  std::vector<Case> c;
  auto add = [&](std::string name, std::string xml, bool opt = true) { c.push_back({std::move(name), std::move(xml), opt, nullptr}); };

  add("leaf", doc("", "<Noop/>"));
  add("wide16", doc("", "<Sequence>" + repeat("<Noop/>", 16) + "</Sequence>"));
  add("wide256", doc("", "<Sequence>" + repeat("<Noop/>", 256) + "</Sequence>"));
  add("deep16_noopt", doc("", nest("<Sequence>", "</Sequence>", 16, "<Noop/>")), false);
  add("deep64_noopt", doc("", nest("<Sequence>", "</Sequence>", 64, "<Noop/>")), false);
  // Sequence/Fallback 交互は平坦化できない
  // 平坦化できない深さ 16 の経路。各段で失敗する If と、通る Script をはさむ
  add("deep_mixed16", doc(X, nest("<Fallback><If if=\"x &lt; 0\" else=\"Failure\"><Noop/></If><Sequence><Script code=\"x := 1\"/>",
                                  "</Sequence></Fallback>", 8, "<Noop/>")));
  add("resume_deep64_noopt", doc("", nest("<Sequence>", "</Sequence>", 64, "<Running/>")), false);
  add("resume_leaf", doc("", "<Running/>"));

  // 条件：If は入るときだけ、While は毎 tick
  for (int n : {1, 16, 64}) {
    std::string cond = repeat("IsPositive(x: x)", n, " &amp;&amp; ");
    add("if_call" + std::to_string(n), doc(X, "<If if=\"" + cond + "\"><Running/></If>"));
    add("while_call" + std::to_string(n), doc(X, "<While if=\"" + cond + "\"><Running/></While>"));
  }
  // 毎 tick Action が別のキーへ書く（Blackboard 全体の書き込み回数が毎 tick 変わる）
  add("while_call16_writes", doc(X + "<Variable name=\"w\" type=\"int\" initial_value=\"0\"/>",
                                 "<While if=\"" + repeat("IsPositive(x: x)", 16, " &amp;&amp; ") +
                                     "\"><Repeat num_cycles=\"-1\"><WriteInteger out=\"{w}\"/></Repeat></While>"));
  add("while_expr16", doc(X, "<While if=\"" + repeat("x &gt; 0", 16, " &amp;&amp; ") + "\"><Running/></While>"));
  add("while_nested8", doc(X, nest("<While if=\"x &gt; 0\">", "</While>", 8, "<Running/>")));

  add("port_read_bb", doc("<Variable name=\"k\" type=\"int\" initial_value=\"42\"/>", "<ReadInteger in=\"{k}\"/>"));
  add("port_read_lit", doc("", "<ReadInteger in=\"42\"/>"));
  add("port_write", doc("<Variable name=\"w\" type=\"int\" initial_value=\"0\"/>", "<WriteInteger out=\"{w}\"/>"));

  add("start_succeed", doc("", "<Counter limit=\"1\"/>"));
  add("halt_alternate", doc("", "<While if=\"Alternate()\"><Running/></While>"));
  add("timeout_noop", doc("", "<Timeout milliseconds=\"100000\"><Noop/></Timeout>"));
  add("timeout_running", doc("", "<Timeout milliseconds=\"100000\"><Running/></Timeout>"));

  // 1 tick に Action の枠を使わない Script をいくつも通る
  add("script8_seq",
      doc(X, "<Sequence>" + repeat("<Script code=\"x := x + 1\"/>", 8) + "<Noop/></Sequence>"));
  // 失敗する If を 16 個通ってから Noop（セレクタ）
  add("fallback_if16", doc(X, "<Fallback>" + repeat("<If if=\"x &lt; 0\" else=\"Failure\"><Noop/></If>", 16) + "<Noop/></Fallback>"));
  // Fail を 8 回（1 tick に 1 つずつ）
  add("fallback_fail8", doc("", "<Fallback>" + repeat("<Fail/>", 8) + "<Noop/></Fallback>"));

  add("parallel4_running", doc("", "<Parallel success_count=\"4\" failure_count=\"1\">" + repeat("<Running/>", 4) + "</Parallel>"));
  add("parallel16_running", doc("", "<Parallel success_count=\"16\" failure_count=\"1\">" + repeat("<Running/>", 16) + "</Parallel>"));
  add("parallel4_noop", doc("", "<Parallel success_count=\"4\" failure_count=\"1\">" + repeat("<Noop/>", 4) + "</Parallel>"));

  add("repeat_noop", doc("", "<Repeat num_cycles=\"-1\"><Noop/></Repeat>"));
  return c;
}

// bench/trees/kodama/scenarios/robot.xml と同じ形。センサ値も robot.cpp と同じ規則で変える
static Case robot_case(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  std::string text;
  char buffer[4096];
  size_t n;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) text.append(buffer, n);
  std::fclose(f);
  Case c{"robot", text, true, nullptr};
  c.make_sensor = [](Blackboard& bb) -> std::function<void(uint64_t)> {
    std::vector<Slot<int64_t>*> cs, es;
    for (int i = 0; i < 20; i++) cs.push_back(bb.slot<int64_t>("c" + std::to_string(i)));
    for (int i = 0; i < 10; i++) es.push_back(bb.slot<int64_t>("e" + std::to_string(i)));
    return [cs, es](uint64_t tick) {
      if (tick % 10 != 0) return;
      const uint64_t change = tick / 10;
      Slot<int64_t>* s = cs[change % 20];
      s->value = 1 + int64_t(change % 2);
      s->bump();
      const uint64_t phase = change % 100;
      if (phase == 0 || phase == 5)
        for (auto* e : es) {
          e->value = phase == 0 ? 1 : 0;
          e->bump();
        }
    };
  };
  return c;
}

struct Instance {
  std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>();
  std::unique_ptr<Tree> tree;
  std::function<void(uint64_t)> sensor;
};

static Instance instantiate(const Case& c) {
  Instance in;
  TreeBuilder& b = const_cast<TreeBuilder&>(tree_builder());
  b.set_optimization(c.optimize);
  in.tree = b.build(c.xml, c.name == "robot" ? "Robot" : "T", in.bb);
  if (c.make_sensor) in.sensor = c.make_sensor(*in.bb);
  return in;
}

template <bool Sensor>
static inline void run(Instance& in, uint64_t& t, uint64_t count) {
  Tree& tree = *in.tree;
  for (uint64_t i = 0; i < count; i++, t++) {
    if constexpr (Sensor) in.sensor(t);
    if (tree.tick() != Status::Running) tree.initialize();
  }
}

static void step(Instance& in, uint64_t& t, uint64_t count) {
  if (in.sensor) run<true>(in, t, count);
  else run<false>(in, t, count);
}

int main(int argc, char** argv) {
  std::vector<Case> all = cases();
  all.push_back(robot_case(ROBOT_XML));

  if (argc >= 2 && std::strcmp(argv[1], "--list") == 0) {
    for (auto& c : all) std::printf("%s\n", c.name.c_str());
    return 0;
  }

  if (argc >= 4 && std::strcmp(argv[1], "--ir") == 0) {
    for (auto& c : all) {
      if (c.name != argv[2]) continue;
      Instance in = instantiate(c);
      uint64_t t = 0;
      step(in, t, 10000);  // 定常状態へ
      const uint64_t n = std::strtoull(argv[3], nullptr, 10);
      CALLGRIND_TOGGLE_COLLECT;
      step(in, t, n);
      CALLGRIND_TOGGLE_COLLECT;
      std::printf("%s %llu\n", c.name.c_str(), (unsigned long long)n);
      return 0;
    }
    return 1;
  }

  const char* only = argc >= 2 ? argv[1] : nullptr;
  using clock = std::chrono::steady_clock;
  std::printf("case,nodes,median_ns,min_ns,p25_ns,p75_ns\n");
  for (auto& c : all) {
    if (only && c.name != only) continue;
    Instance in = instantiate(c);
    uint64_t t = 0;
    step(in, t, 20000);

    // 1 試行が ~20ms になる tick 数
    uint64_t iters = 1000;
    for (;;) {
      auto s = clock::now();
      step(in, t, iters);
      double e = std::chrono::duration<double>(clock::now() - s).count();
      if (e > 0.005) {
        iters = std::max<uint64_t>(1000, uint64_t(iters * 0.02 / e));
        break;
      }
      iters *= 4;
    }
    // 位相がずれないよう、試行の tick 数は robot の周期 (1000) の倍数にそろえる
    iters = (iters + 999) / 1000 * 1000;

    const int trials = 31;
    std::vector<double> ns;
    for (int r = 0; r < trials; r++) {
      auto s = clock::now();
      step(in, t, iters);
      ns.push_back(std::chrono::duration<double, std::nano>(clock::now() - s).count() / double(iters));
    }
    std::sort(ns.begin(), ns.end());
    std::printf("%s,%zu,%.2f,%.2f,%.2f,%.2f\n", c.name.c_str(), in.tree->size(), ns[trials / 2], ns[0], ns[trials / 4],
                ns[trials * 3 / 4]);
    std::fflush(stdout);
  }
  return 0;
}
