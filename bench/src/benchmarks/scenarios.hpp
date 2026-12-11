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

// 条件30個の Reactive なツリー（robot.xml）. センサ値 c* が10 tick に1回変わり、1000 tick に1回、緊急停止 e* が50 tick の間立つ
template <class Tree>
Latency run_robot(Tree& tree) {
  const int ticks = 200000;
  const int sensor_period = 10;
  const int task_conditions = 20;
  const int emergency_conditions = 10;
  const int emergency_period = 100;
  const int emergency_duration = 5;

  return latency(ticks, sensor_period, [&] { tree.tick(); }, [&](int change) {
    // c0..c19 のどれか1つを 1 と 2 で切り替える（条件は true のまま）
    tree.set("c" + std::to_string(change % task_conditions), 1 + change % 2);

    const int phase = change % emergency_period;
    if (phase == 0 || phase == emergency_duration) {
      for (int index = 0; index < emergency_conditions; index++) tree.set("e" + std::to_string(index), phase == 0 ? 1 : 0);
    }
  });
}

// 独自ロボコン（trees/*/contests/）. 環境の変化は spec の event に従い、10 tick に1回、tick の前に書き換える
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
