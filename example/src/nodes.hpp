#pragma once
#include <kodama/kodama.hpp>

#include <chrono>
#include <cstdio>
#include <string>

#include "world.hpp"

using namespace kodama;
using std::chrono::milliseconds;

struct IsBatteryLow : Leaf {
  In<double> battery, threshold;

  IsBatteryLow(Binder& binder)
      : battery(binder.in<double>("battery")),
        threshold(binder.in<double>("threshold")) {
    binder.set_pure();
  }

  Status tick(Context&) override {
    return *battery < *threshold ? Status::Success : Status::Failure;
  }
};

struct MoveTo : Leaf {
  In<std::string> goal;
  In<int> duration_milliseconds;
  bool moving = false;
  Clock::time_point arrival{};

  MoveTo(Binder& binder)
      : goal(binder.in<std::string>("goal")),
        duration_milliseconds(binder.in<int>("duration_milliseconds")) {}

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
  In<bool> visible;

  WaitForItem(Binder& binder)
      : visible(binder.in<bool>("visible")) {}

  Status tick(Context&) override {
    return *visible ? Status::Success : Status::Running;
  }
};

// Retry の動きを見せるため、1回おきに失敗する
struct Grasp : Leaf {
  Out<bool> holding;
  World& world;
  int attempts = 0;

  Grasp(Binder& binder, World& world)
      : holding(binder.out<bool>("holding")),
        world(world) {}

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
  In<double> battery, target;
  World& world;

  Charge(Binder& binder, World& world)
      : battery(binder.in<double>("battery")),
        target(binder.in<double>("target")),
        world(world) {}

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
