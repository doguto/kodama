#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <vector>

#include "common/alloc_counter.hpp"

struct Result {
  double nanoseconds;
  double allocations;
};

// 1回あたり約 0.15 秒になる反復回数を決めてから5回計測し、中央値を返す
template <class F>
Result measure(F&& function) {
  using clock = std::chrono::steady_clock;

  for (int index = 0; index < 100; index++) function();

  long iterations = 1;
  for (;;) {
    auto started_at = clock::now();
    for (long index = 0; index < iterations; index++) function();
    double elapsed = std::chrono::duration<double>(clock::now() - started_at).count();
    if (elapsed > 0.02) {
      iterations = std::max(1L, long(iterations * 0.15 / elapsed));
      break;
    }
    iterations *= 4;
  }

  const int runs = 5;
  std::vector<double> nanoseconds;
  long long allocations_before = allocation_count;
  for (int repetition = 0; repetition < runs; repetition++) {
    auto started_at = clock::now();
    for (long index = 0; index < iterations; index++) function();
    nanoseconds.push_back(std::chrono::duration<double, std::nano>(clock::now() - started_at).count() / iterations);
  }

  std::sort(nanoseconds.begin(), nanoseconds.end());
  return { nanoseconds[runs / 2], double(allocation_count - allocations_before) / (double(runs) * iterations) };
}

struct Latency {
  double mean, percentile_50, percentile_99, percentile_999, max, allocations;
};

// 1 tick ずつ時間を測る。sensor(e) は sensor_period tick ごとに tick の前に呼ばれ、入力を書き換える
template <class Tick, class Sensor>
Latency latency(int ticks, int sensor_period, Tick&& tick, Sensor&& sensor) {
  using clock = std::chrono::steady_clock;

  std::vector<double> nanoseconds;
  nanoseconds.reserve(ticks);
  long long allocations_before = allocation_count;

  for (int index = 0; index < 2000; index++) tick();

  for (int index = 0; index < ticks; index++) {
    if (index % sensor_period == 0) sensor(index / sensor_period);
    auto started_at = clock::now();
    tick();
    nanoseconds.push_back(std::chrono::duration<double, std::nano>(clock::now() - started_at).count());
  }

  double allocations = double(allocation_count - allocations_before) / ticks;

  std::sort(nanoseconds.begin(), nanoseconds.end());
  auto percentile = [&](double fraction) {
    return nanoseconds[std::min(nanoseconds.size() - 1, std::size_t(fraction * nanoseconds.size()))];
  };

  double mean = 0;
  for (double sample : nanoseconds) mean += sample;
  mean /= nanoseconds.size();

  return { mean, percentile(0.5), percentile(0.99), percentile(0.999), nanoseconds.back(), allocations };
}
