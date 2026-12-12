#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include "common/contest.hpp"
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

// 独自ロボコン（trees/*/scenarios/）. 環境の変化は spec の event に従い、10 tick に1回、tick の前に書き換える
template <class Tree>
Latency run_contest(Tree& tree, const contest::Spec& spec, const char* engine) {
  const int ticks = 200000;
  const int sensor_period = 10;

  Latency result = latency(ticks, sensor_period, [&] { tree.tick(); }, [&](int change) {
    contest::apply_events(
        spec.events,
        change,
        [&](const std::string& key) { return tree.get(key); },
        [&](const std::string& key, int64_t value) { tree.set(key, value); });
  });

  // エンジンどうしが同じように動いたかを、得点で確かめる
  std::fprintf(stderr, "%s: %s scored %lld\n", spec.name.c_str(), engine, static_cast<long long>(tree.get(spec.score)));
  return result;
}
