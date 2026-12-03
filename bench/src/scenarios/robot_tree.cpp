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
//   ReactiveSequence: [IsPositive{c0}..{c19}] -> Sequence(ReadInteger x30, Running)   (メインタスク。条件はすべて true)
//   Running                                                     (待機)
constexpr int kEmergencyConditions = 10;
constexpr int kTaskConditions = 20;
constexpr int kTaskSteps = 30;

template <class T>
void build(T& tree) {
  for (int index = 0; index < kEmergencyConditions; index++) tree.set("e" + std::to_string(index), 0);
  for (int index = 0; index < kTaskConditions; index++) tree.set("c" + std::to_string(index), 1);
  tree.begin(Control::ReactiveFallback);
  tree.begin(Control::ReactiveSequence);
  for (int index = 0; index < kEmergencyConditions; index++) tree.leaf("IsPositive", { { "x", "{e" + std::to_string(index) + "}" } });
  tree.leaf("Running");
  tree.end();
  tree.begin(Control::ReactiveSequence);
  for (int index = 0; index < kTaskConditions; index++) tree.leaf("IsPositive", { { "x", "{c" + std::to_string(index) + "}" } });
  tree.begin(Control::Sequence);
  for (int index = 0; index < kTaskSteps; index++) tree.leaf("ReadInteger", { { "in", "{c" + std::to_string(index % kTaskConditions) + "}" } });
  tree.leaf("Running");
  tree.end();
  tree.end();
  tree.leaf("Running");
  tree.end();
}

}  // namespace

void bench_robot_tree() {
  const int ticks = 200000;
  const int sensor_period = 10;

  btcpp_engine::Tree btcpp_tree;
  kodama_engine::Tree kodama_tree;
  build(btcpp_tree);
  build(kodama_tree);
  btcpp_tree.finalize();
  kodama_tree.finalize();

  // センサ値の変化: 条件 c0..c19 のどれか1つの値を 1 と 2 で切り替える（条件はずっと true のまま）
  std::vector<std::string> keys;
  for (int index = 0; index < kTaskConditions; index++) keys.push_back("c" + std::to_string(index));
  std::vector<kodama::Slot<int>*> slots;
  for (const auto& key : keys) slots.push_back(kodama_tree.blackboard().slot<int>(key));

  Latency first_latency = latency(ticks, sensor_period, [&] { btcpp_tree.tick(); },
                       [&](int emergency) { btcpp_tree.blackboard().set(keys[emergency % kTaskConditions], 1 + emergency % 2); });
  Latency second_latency = latency(ticks, sensor_period, [&] { kodama_tree.tick(); }, [&](int emergency) {
    auto* slot = slots[emergency % kTaskConditions];
    slot->value = 1 + emergency % 2;
    slot->bump();
  });

  const int size = int(kodama_tree.size());
  auto row = [&](const char* label, double Latency::*field) {
    print_row("tree_latency", label, size, { first_latency.*field, first_latency.allocations }, { second_latency.*field, second_latency.allocations });
  };
  row("mean", &Latency::mean);
  row("p50", &Latency::percentile_50);
  row("p99", &Latency::percentile_99);
  row("p99.9", &Latency::percentile_999);
  row("max", &Latency::max);
}
