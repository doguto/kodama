#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "benchmarks/benchmarks.hpp"
#include "common/measure.hpp"
#include "common/report.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"

// trees/{btcpp,kodama}/scenarios/delivery.xml を 20万 tick 回し、tick 時間の分布を比べる
void bench_delivery() {
  const int ticks = 200000;
  const int sensor_period = 10;

  // センサの更新 12 回（120 tick）に1回、コンベアに荷物が届く
  const int item_period = 12;

  kodama_engine::Tree kodama_tree("scenarios/delivery", "Delivery");
  btcpp_engine::Tree btcpp_tree("scenarios/delivery", "Delivery", kodama_tree.variables());

  auto run = [&](auto& tree) {
    int64_t battery = 100;
    bool item_present = false;
    int64_t holding_before = 0;

    Latency result = latency(ticks, sensor_period, [&] { tree.tick(); }, [&](int change) {
      battery = std::clamp<int64_t>(battery + (tree.get("charging") ? 3 : -1), 0, 100);

      const int64_t holding = tree.get("holding");
      if (holding && !holding_before) item_present = false;
      holding_before = holding;
      if (change % item_period == 0) item_present = true;

      tree.set("battery", battery);
      tree.set("item_visible", item_present ? 1 : 0);
    });

    // 両エンジンが同じように動いたかを、配達した数で確かめる
    std::fprintf(stderr, "delivery: delivered %lld\n", static_cast<long long>(tree.get("delivered")));
    return result;
  };

  Latency btcpp_latency = run(btcpp_tree);
  Latency kodama_latency = run(kodama_tree);

  const int size = int(kodama_tree.size());
  auto row = [&](const char* label, double Latency::*field) {
    print_row(
        "delivery",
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
