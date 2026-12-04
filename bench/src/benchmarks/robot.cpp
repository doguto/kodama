#include <string>

#include "benchmarks/benchmarks.hpp"
#include "common/measure.hpp"
#include "common/report.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"

// trees/{btcpp,kodama}/scenarios/robot.xml を 20万 tick 回し、tick 時間の分布を比べる
void bench_robot() {
  const int ticks = 200000;
  const int sensor_period = 10;
  const int task_conditions = 20;
  const int emergency_conditions = 10;

  // センサの更新 100 回（1000 tick）に1回緊急停止が立ち、5 回（50 tick）で解除される
  const int emergency_period = 100;
  const int emergency_duration = 5;

  kodama_engine::Tree kodama_tree("scenarios/robot", "Robot");
  btcpp_engine::Tree btcpp_tree("scenarios/robot", "Robot", kodama_tree.variables());

  auto run = [&](auto& tree) {
    return latency(ticks, sensor_period, [&] { tree.tick(); }, [&](int change) {
      // c0..c19 のどれか1つを 1 と 2 で切り替える（条件は true のまま）
      tree.set("c" + std::to_string(change % task_conditions), 1 + change % 2);

      const int phase = change % emergency_period;
      if (phase == 0 || phase == emergency_duration) {
        for (int index = 0; index < emergency_conditions; index++) tree.set("e" + std::to_string(index), phase == 0 ? 1 : 0);
      }
    });
  };

  Latency btcpp_latency = run(btcpp_tree);
  Latency kodama_latency = run(kodama_tree);

  const int size = int(kodama_tree.size());
  auto row = [&](const char* label, double Latency::*field) {
    print_row(
        "robot",
        label,
        size,
        { btcpp_latency.*field, btcpp_latency.allocations },
        { kodama_latency.*field, kodama_latency.allocations });
  };

  row("mean", &Latency::mean);
  row("p50", &Latency::percentile_50);
  row("p99", &Latency::percentile_99);
  row("p99.9", &Latency::percentile_999);
  row("max", &Latency::max);
}
