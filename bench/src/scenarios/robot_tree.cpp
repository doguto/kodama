#include <kodama/blackboard/slot.hpp>

#include <string>
#include <vector>

#include "common/measure.hpp"
#include "common/report.hpp"
#include "common/tree_spec.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"
#include "scenarios/scenarios.hpp"

namespace {

// ReactiveFallback
//   ReactiveSequence: [IsPositive{e0}..{e9}] -> Running        (緊急分岐。e* はすべて <=0 なので先頭で失敗)
//   ReactiveSequence: [IsPositive{c0}..{c19}] -> Sequence(ReadInt x30, Running)   (メインタスク。条件はすべて true)
//   Running                                                     (待機)
constexpr int kEmergencyConds = 10;
constexpr int kTaskConds = 20;
constexpr int kTaskSteps = 30;

template <class T>
void build(T& t) {
  for (int i = 0; i < kEmergencyConds; i++) t.set("e" + std::to_string(i), 0);
  for (int i = 0; i < kTaskConds; i++) t.set("c" + std::to_string(i), 1);
  t.begin(Control::ReactiveFallback);
  t.begin(Control::ReactiveSequence);
  for (int i = 0; i < kEmergencyConds; i++) t.leaf("IsPositive", { { "x", "{e" + std::to_string(i) + "}" } });
  t.leaf("Running");
  t.end();
  t.begin(Control::ReactiveSequence);
  for (int i = 0; i < kTaskConds; i++) t.leaf("IsPositive", { { "x", "{c" + std::to_string(i) + "}" } });
  t.begin(Control::Sequence);
  for (int i = 0; i < kTaskSteps; i++) t.leaf("ReadInt", { { "in", "{c" + std::to_string(i % kTaskConds) + "}" } });
  t.leaf("Running");
  t.end();
  t.end();
  t.leaf("Running");
  t.end();
}

}  // namespace

void bench_robot_tree() {
  const int ticks = 200000;
  const int sensor_period = 10;

  bt::Tree a;
  kd::Tree b;
  build(a);
  build(b);
  a.finalize();
  b.finalize();

  // センサ値の変化: 条件 c0..c19 のどれか1つの値を 1 と 2 で切り替える（条件はずっと true のまま）
  std::vector<std::string> keys;
  for (int i = 0; i < kTaskConds; i++) keys.push_back("c" + std::to_string(i));
  std::vector<kodama::Slot<int>*> slots;
  for (const auto& k : keys) slots.push_back(b.blackboard().slot<int>(k));

  Latency la = latency(ticks, sensor_period, [&] { a.tick(); },
                       [&](int e) { a.blackboard().set(keys[e % kTaskConds], 1 + e % 2); });
  Latency lb = latency(ticks, sensor_period, [&] { b.tick(); }, [&](int e) {
    auto* s = slots[e % kTaskConds];
    s->value = 1 + e % 2;
    s->bump();
  });

  const int n = int(b.size());
  auto row = [&](const char* label, double Latency::*field) {
    print_row("tree_latency", label, n, { la.*field, la.allocs }, { lb.*field, lb.allocs });
  };
  row("mean", &Latency::mean);
  row("p50", &Latency::p50);
  row("p99", &Latency::p99);
  row("p99.9", &Latency::p999);
  row("max", &Latency::max);
}
