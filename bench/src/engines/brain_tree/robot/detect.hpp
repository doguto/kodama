#pragma once
#include <BrainTree.h>

#include <utility>

#include "scenarios/robot.hpp"

namespace brain_tree_engine::robot {

// カメラの認識サービスを呼び、光っている的をブラックボードの target に書く
struct DetectTarget : BrainTree::Leaf {
  DetectTarget(BrainTree::Blackboard::Ptr blackboard, scenario::Robot& robot) : Leaf(std::move(blackboard)), robot(robot) {}
  scenario::Robot& robot;

  Status update() override {
    blackboard->setInt("target", static_cast<int>(robot.detect_target()));
    return Status::Success;
  }
};

// つかんでいるブロックの色をブラックボードの color に書く
struct DetectColor : BrainTree::Leaf {
  DetectColor(BrainTree::Blackboard::Ptr blackboard, scenario::Robot& robot) : Leaf(std::move(blackboard)), robot(robot) {}
  scenario::Robot& robot;

  Status update() override {
    blackboard->setString("color", robot.detect_color());
    return Status::Success;
  }
};

}  // namespace brain_tree_engine::robot
