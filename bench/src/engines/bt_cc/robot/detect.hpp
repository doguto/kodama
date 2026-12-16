#pragma once
#include <bt.h>

#include <cstdint>
#include <string>

#include "scenarios/robot.hpp"

namespace bt_cc_engine::robot {

// カメラの認識サービスを呼び、光っている的を返す
struct DetectTarget : bt::ActionNode {
  DetectTarget(scenario::Robot* robot, int64_t* target) : robot(*robot), target(*target) {}
  scenario::Robot& robot;
  int64_t& target;

  bt::Status Update(const bt::Context&) override {
    target = robot.detect_target();
    return bt::Status::SUCCESS;
  }
};

// つかんでいるブロックの色を返す
struct DetectColor : bt::ActionNode {
  DetectColor(scenario::Robot* robot, std::string* color) : robot(*robot), color(*color) {}
  scenario::Robot& robot;
  std::string& color;

  bt::Status Update(const bt::Context&) override {
    color = robot.detect_color();
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine::robot
