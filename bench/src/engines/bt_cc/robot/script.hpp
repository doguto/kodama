#pragma once
#include <bt.h>

#include <functional>

namespace bt_cc_engine::robot {

// ツリーの状態を書き換える（kodama・BT.CPP の Script に当たる）
struct Run : bt::ActionNode {
  explicit Run(std::function<void()> body) : body(std::move(body)) {}
  std::function<void()> body;

  bt::Status Update(const bt::Context&) override {
    body();
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine::robot
