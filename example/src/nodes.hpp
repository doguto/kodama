#pragma once
#include <kodama/kodama.hpp>

#include <chrono>
#include <cstdio>
#include <string>

#include "world.hpp"

using namespace kodama;
using std::chrono::milliseconds;

struct IsBatteryLow : Leaf {
  In<double> battery{this, "battery"};
  In<double> threshold{this, "threshold"};

  IsBatteryLow() { pure = true; }

  Status tick(Context&) override {
    return *battery < *threshold ? Status::Success : Status::Failure;
  }
};

struct MoveTo : Leaf {
  In<std::string> goal{this, "goal"};
  In<int> duration_milliseconds{this, "duration_milliseconds"};
  bool moving = false;
  Clock::time_point arrival{};

  Status tick(Context& context) override {
    if (!moving) {
      moving = true;
      arrival = context.now() + milliseconds(*duration_milliseconds);
      std::printf("[MoveTo] -> %s\n", goal->c_str());
    }

    if (context.now() < arrival) return Status::Running;

    moving = false;
    return Status::Success;
  }

  void halt() override {
    moving = false;
    std::printf("[MoveTo] %s: interrupted\n", goal->c_str());
  }
};

struct WaitForItem : Leaf {
  In<bool> visible{this, "visible"};

  Status tick(Context&) override {
    return *visible ? Status::Success : Status::Running;
  }
};

// Retry の動きを見せるため、1回おきに失敗する
struct Grasp : Leaf {
  explicit Grasp(World& world) : world(world) {}

  World& world;
  Out<bool> holding{this, "holding"};
  int attempts = 0;

  Status tick(Context&) override {
    if (++attempts % 2 == 1) {
      std::printf("[Grasp] slipped\n");
      return Status::Failure;
    }

    std::printf("[Grasp] ok\n");
    world.item_present = false;
    holding.set(true);
    return Status::Success;
  }
};

struct Charge : Leaf {
  explicit Charge(World& world) : world(world) {}

  World& world;
  In<double> battery{this, "battery"};
  In<double> target{this, "target"};

  Status tick(Context&) override {
    if (!world.charging) {
      world.charging = true;
      std::printf("[Charge] start (battery %.2f)\n", *battery);
    }

    if (*battery < *target) return Status::Running;

    world.charging = false;
    std::printf("[Charge] done (battery %.2f)\n", *battery);
    return Status::Success;
  }

  void halt() override {
    world.charging = false;
  }
};
