#pragma once
#include <kodama/kodama.hpp>

#include <chrono>
#include <cstdio>
#include <string>

#include "commands.hpp"

using namespace kodama;
using std::chrono::milliseconds;

// battery と item_visible はシミュレータが決まった名前で post する。ロボットに1つしかない値なので、
// '@' 付きでどの深さの SubTree からでも根のキーを読む
struct IsBatteryLow : Condition {
  ReadonlyUse<double> battery{this, "@battery"};
  In<double> threshold{this, "threshold"};

  bool evaluate() override { return *battery < *threshold; }
};

struct MoveTo : Action {
  In<std::string> goal{this, "goal"};
  In<int> duration_milliseconds{this, "duration_milliseconds"};
  bool moving = false;
  Clock::time_point arrival{};

  Status on_tick() override {
    if (!moving) {
      moving = true;
      arrival = context().now() + milliseconds(*duration_milliseconds);
      std::printf("[MoveTo] -> %s\n", goal->c_str());
    }

    if (context().now() < arrival) return Status::Running;

    moving = false;
    return Status::Success;
  }

  void on_halt() override {
    moving = false;
    std::printf("[MoveTo] %s: interrupted\n", goal->c_str());
  }
};

struct WaitForItem : Action {
  ReadonlyUse<bool> visible{this, "@item_visible"};

  Status on_tick() override {
    return *visible ? Status::Success : Status::Running;
  }
};

// Retry の動きを見せるため、1回おきに失敗する
struct Grasp : Action {
  explicit Grasp(Commands& commands) : commands(commands) {}

  Commands& commands;
  Out<bool> holding{this, "holding"};
  int attempts = 0;

  Status on_tick() override {
    if (++attempts % 2 == 1) {
      std::printf("[Grasp] slipped\n");
      return Status::Failure;
    }

    std::printf("[Grasp] ok\n");
    commands.grasps.fetch_add(1);
    holding.set(true);
    return Status::Success;
  }
};

struct Charge : Action {
  explicit Charge(Commands& commands) : commands(commands) {}

  Commands& commands;
  ReadonlyUse<double> battery{this, "@battery"};
  In<double> target{this, "target"};

  Status on_tick() override {
    if (!commands.charging) {
      commands.charging = true;
      std::printf("[Charge] start (battery %.2f)\n", *battery);
    }

    if (*battery < *target) return Status::Running;

    commands.charging = false;
    std::printf("[Charge] done (battery %.2f)\n", *battery);
    return Status::Success;
  }

  void on_halt() override {
    commands.charging = false;
  }
};
