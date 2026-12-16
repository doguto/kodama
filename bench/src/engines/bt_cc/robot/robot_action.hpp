#pragma once
#include <bt.h>

#include <cstdint>

#include "scenarios/robot.hpp"

namespace bt_cc_engine::robot {

// アクションサーバーへゴールを送り、終わるまで待つ葉の共通部分. bt.cc には halt がなく、中断された葉は
// 途中のまま残る. 前の tick に tick されていなければ（中断されて入り直したら）ゴールを送り直す.
// 前のゴールは新しいゴールに置き換わる
struct RobotAction : bt::ActionNode {
  struct Blob : bt::NodeBlob {
    uint64_t goal = 0;
    bool sent = false;
  };

  explicit RobotAction(scenario::Robot* robot) : robot(*robot) {}
  scenario::Robot& robot;

  virtual uint64_t send_goal() = 0;
  virtual scenario::GoalStatus status(uint64_t goal) = 0;

  bt::NodeBlob* GetNodeBlob() const override { return GetNodeBlobHelper<Blob>(); }

  void OnEnter(const bt::Context&) override { GetNodeBlobHelper<Blob>()->sent = false; }

  bt::Status Update(const bt::Context& context) override {
    Blob* blob = GetNodeBlobHelper<Blob>();
    if (!blob->sent || blob->lastSeq + 1 != context.seq) {
      blob->goal = send_goal();
      blob->sent = true;
    }
    switch (status(blob->goal)) {
      case scenario::GoalStatus::Running: return bt::Status::RUNNING;
      case scenario::GoalStatus::Succeeded: return bt::Status::SUCCESS;
      default: return bt::Status::FAILURE;
    }
  }
};

}  // namespace bt_cc_engine::robot
