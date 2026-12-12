#pragma once
#include <kodama/kodama.hpp>

#include "scenarios/robot.hpp"

using namespace kodama;

namespace kodama_engine::robot {

// グリッパーのサービスを呼んで、今いる場所の物をつかむ
struct Grasp : SyncAction {
  explicit Grasp(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;

  NodeResult tick() override { return done(robot.grasp() ? Status::Success : Status::Failure); }
};

// つかんでいる物を置く
struct Release : SyncAction {
  explicit Release(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;

  NodeResult tick() override {
    robot.release();
    return done(Status::Success);
  }
};

// 発射機に込めた玉を撃つ
struct Shoot : SyncAction {
  explicit Shoot(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;

  NodeResult tick() override {
    robot.shoot();
    return done(Status::Success);
  }
};

}  // namespace kodama_engine::robot
