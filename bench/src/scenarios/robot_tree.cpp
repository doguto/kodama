#include <string>

#include "common/measure.hpp"
#include "common/report.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"
#include "scenarios/scenarios.hpp"

// trees/{btcpp,kodama}/robot.xml を 20万 tick 回し、tick 時間の分布を比べる
void bench_robot_tree() {
  const int ticks = 200000;
  const int sensor_period = 10;
  const int task_conditions = 20;

  kodama_engine::Tree kodama_tree("robot", "Robot");
  btcpp_engine::Tree btcpp_tree("robot", "Robot", kodama_tree.variables());

  // センサ値の変化: c0..c19 のどれか1つを 1 と 2 で切り替える（条件はずっと true のまま）
  auto run = [&](auto& tree) {
    return latency(ticks, sensor_period, [&] { tree.tick(); }, [&](int change) {
      tree.set("c" + std::to_string(change % task_conditions), 1 + change % 2);
    });
  };
  Latency btcpp_latency = run(btcpp_tree);
  Latency kodama_latency = run(kodama_tree);

  const int size = int(kodama_tree.size());
  auto row = [&](const char* label, double Latency::*field) {
    print_row("tree_latency", label, size, { btcpp_latency.*field, btcpp_latency.allocations }, { kodama_latency.*field, kodama_latency.allocations });
  };
  row("mean", &Latency::mean);
  row("p50", &Latency::percentile_50);
  row("p99", &Latency::percentile_99);
  row("p99.9", &Latency::percentile_999);
  row("max", &Latency::max);
}
