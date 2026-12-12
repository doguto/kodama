#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "common/measure.hpp"

// trees/*/scenarios/ のツリーを、センサの値を書き換えながら 20万 tick 回す. Tree は tick()・set()・get() を持つ

// 配達ロボット（delivery.xml）. 電池は10 tick に1減り（充電中は3増え）、荷物は120 tick に1個届いて、つかむと消える
template <class Tree>
Latency run_delivery(Tree& tree, const char* engine) {
  const int ticks = 200000;
  const int sensor_period = 10;
  const int item_period = 12;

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

  // エンジンどうしが同じように動いたかを、配達した数で確かめる
  std::fprintf(stderr, "delivery: %s delivered %lld\n", engine, static_cast<long long>(tree.get("delivered")));
  return result;
}
