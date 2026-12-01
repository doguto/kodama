#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <vector>

#include "common/alloc_counter.hpp"

struct Result {
  double ns;
  double allocs;
};

// 1回あたり約 0.15 秒になる反復回数を決めてから5回計測し、中央値を返す
template <class F>
Result measure(F&& f) {
  using clock = std::chrono::steady_clock;
  for (int i = 0; i < 100; i++) f();
  long iters = 1;
  for (;;) {
    auto t0 = clock::now();
    for (long i = 0; i < iters; i++) f();
    double dt = std::chrono::duration<double>(clock::now() - t0).count();
    if (dt > 0.02) {
      iters = std::max(1L, long(iters * 0.15 / dt));
      break;
    }
    iters *= 4;
  }
  const int runs = 5;
  std::vector<double> ns;
  long long a0 = g_allocs;
  for (int r = 0; r < runs; r++) {
    auto t0 = clock::now();
    for (long i = 0; i < iters; i++) f();
    ns.push_back(std::chrono::duration<double, std::nano>(clock::now() - t0).count() / iters);
  }
  std::sort(ns.begin(), ns.end());
  return { ns[runs / 2], double(g_allocs - a0) / (double(runs) * iters) };
}

struct Latency {
  double mean, p50, p99, p999, max, allocs;
};

// 1 tick ずつ時間を測る。sensor(e) は sensor_period tick ごとに tick の前に呼ばれ、入力を書き換える
template <class Tick, class Sensor>
Latency latency(int ticks, int sensor_period, Tick&& tick, Sensor&& sensor) {
  using clock = std::chrono::steady_clock;
  std::vector<double> ns;
  ns.reserve(ticks);
  long long a0 = g_allocs;
  for (int i = 0; i < 2000; i++) tick();
  for (int i = 0; i < ticks; i++) {
    if (i % sensor_period == 0) sensor(i / sensor_period);
    auto t0 = clock::now();
    tick();
    ns.push_back(std::chrono::duration<double, std::nano>(clock::now() - t0).count());
  }
  double allocs = double(g_allocs - a0) / ticks;
  std::sort(ns.begin(), ns.end());
  auto q = [&](double p) { return ns[std::min(ns.size() - 1, std::size_t(p * ns.size()))]; };
  double mean = 0;
  for (double x : ns) mean += x;
  mean /= ns.size();
  return { mean, q(0.5), q(0.99), q(0.999), ns.back(), allocs };
}
