#pragma once
#include <BrainTree.h>

#include <cstdint>
#include <utility>

#include "engines/brain_tree/nodes/interruption.hpp"
#include "scenarios/robot.hpp"

namespace brain_tree_engine::robot {

// アクションサーバーへゴールを送り、終わるまで待つ葉の共通部分. BrainTree には halt がなく、中断された葉は
// Running のまま残る. 前の tick に tick されていなければ（中断されて入り直したら）ゴールを送り直す.
// 前のゴールは新しいゴールに置き換わる
struct RobotAction : BrainTree::Leaf {
  RobotAction(BrainTree::Blackboard::Ptr blackboard, scenario::Robot& robot, const uint64_t* tick)
      : Leaf(std::move(blackboard)), robot(robot), interruption(tick) {}
  scenario::Robot& robot;
  Interruption interruption;
  uint64_t goal = 0;
  bool sent = false;

  virtual uint64_t send_goal() = 0;
  virtual scenario::GoalStatus status_of(uint64_t goal) = 0;

  void initialize() override { sent = false; }

  Status update() override {
    if (interruption.resumed_after_gap() || !sent) {
      goal = send_goal();
      sent = true;
    }
    switch (status_of(goal)) {
      case scenario::GoalStatus::Running: return Status::Running;
      case scenario::GoalStatus::Succeeded: return Status::Success;
      default: return Status::Failure;
    }
  }
};

}  // namespace brain_tree_engine::robot
