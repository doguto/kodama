#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>
#include <string>

#include "scenarios/robot.hpp"

using namespace kodama;

namespace kodama_engine::robot {

// カメラの認識サービスを呼び、光っている的を返す
struct DetectTarget : SyncAction {
  explicit DetectTarget(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;
  Out<int64_t> target{this, "target"};

  NodeResult tick() override {
    target.set(robot.detect_target());
    return done(Status::Success);
  }
};

// つかんでいるブロックの色を返す
struct DetectColor : SyncAction {
  explicit DetectColor(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;
  Out<std::string> color{this, "color"};

  NodeResult tick() override {
    color.set(robot.detect_color());
    return done(Status::Success);
  }
};

}  // namespace kodama_engine::robot
