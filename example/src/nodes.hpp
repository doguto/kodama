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

  IsBatteryLow(Binder& b) : battery(b.in<double>("battery")), threshold(b.in<double>("threshold")) { b.set_pure(); }

  Status tick(Ctx&) override {
    return *battery < *threshold ? Status::Success : Status::Failure;
  }
};

struct MoveTo : Leaf {
  In<std::string> goal;
  In<int> msec;
  bool moving = false;
  Clock::time_point arrival{};

  MoveTo(Binder& b) : goal(b.in<std::string>("goal")), msec(b.in<int>("msec")) {}

  Status tick(Ctx& ctx) override {
    if (!moving) {
      moving = true;
      arrival = ctx.now() + milliseconds(*msec);
      std::printf("[MoveTo] -> %s\n", goal->c_str());
    }

    if (ctx.now() < arrival) return Status::Running;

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

  WaitForItem(Binder& b) : visible(b.in<bool>("visible")) {}

  Status tick(Ctx&) override {
    return *visible ? Status::Success : Status::Running;
  }
};

// Retry の動きを見せるため、1回おきに失敗する
struct Grasp : Leaf {
  Out<bool> holding;
  World& world;
  int attempts = 0;

  Grasp(Binder& b, World& w) : holding(b.out<bool>("holding")), world(w) {}

  Status tick(Ctx&) override {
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

  Charge(Binder& b, World& w) : battery(b.in<double>("battery")), target(b.in<double>("target")), world(w) {}

  Status tick(Ctx&) override {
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
