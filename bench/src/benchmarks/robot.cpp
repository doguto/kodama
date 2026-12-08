#include "benchmarks/benchmarks.hpp"
#include "benchmarks/scenarios.hpp"
#include "common/measure.hpp"
#include "common/report.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"

// trees/{btcpp,kodama}/scenarios/robot.xml を 20万 tick 回し、tick 時間の分布を比べる
void bench_robot() {
  kodama_engine::Tree kodama_tree("scenarios/robot", "Robot");
  btcpp_engine::Tree btcpp_tree("scenarios/robot", "Robot", kodama_tree.variables());

  Latency btcpp_latency = run_robot(btcpp_tree);
  Latency kodama_latency = run_robot(kodama_tree);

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
