#pragma once
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

#include "common/alloc_counter.hpp"
#include "common/measure.hpp"
#include "scenarios/robot.hpp"

namespace scenario {

// ROS 2 のノードの代わりに回す. 毎 tick の前に競技場を 1 tick 進め、10 tick ごとにセンサの値を publish(readings) で
// ツリーへ送る（購読コールバックに当たる）. tick() の時間とメモリ確保だけを測る. 2000 tick 回してから 20万 tick を測る
template <class Tick, class Publish>
Latency run(const char* rule, const char* engine, Robot& robot, Tick&& tick, Publish&& publish) {
  using clock = std::chrono::steady_clock;
  const int warmup = 2000;
  const int ticks = 200000;
  const int sensor_period = 10;

  std::vector<double> nanoseconds;
  nanoseconds.reserve(ticks);
  long long allocations = 0;

  publish(robot.readings());
  for (int index = 0; index < warmup + ticks; index++) {
    robot.step();
    if (index % sensor_period == 0) publish(robot.readings());

    const long long allocations_before = allocation_count;
    auto started_at = clock::now();
    tick();
    auto elapsed = std::chrono::duration<double, std::nano>(clock::now() - started_at).count();
    if (index >= warmup) {
      nanoseconds.push_back(elapsed);
      allocations += allocation_count - allocations_before;
    }
  }

  // ライブラリどうしが同じように動いたかを、得点で確かめる
  std::fprintf(stderr, "%s: %s scored %lld\n", rule, engine, static_cast<long long>(robot.score()));

  std::sort(nanoseconds.begin(), nanoseconds.end());
  auto percentile = [&](double fraction) {
    return nanoseconds[std::min(nanoseconds.size() - 1, std::size_t(fraction * nanoseconds.size()))];
  };
  double mean = 0;
  for (double sample : nanoseconds) mean += sample;
  mean /= nanoseconds.size();
  return { mean, percentile(0.5), percentile(0.99), percentile(0.999), nanoseconds.back(),
           double(allocations) / ticks };
}

}  // namespace scenario
