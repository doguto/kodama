#pragma once
#include <bt.h>

namespace bt_cc_engine {

// bt.cc には halt がなく、中断されたノードは途中の状態のまま残る. 前の tick に tick されていなければ、
// 子の状態を戻してから tick する. 状態を持つライブラリのノード（StatefulSequence・Timeout など）に被せる
struct RestartAfterInterruption : bt::DecoratorNode {
  bt::Status Update(const bt::Context& context) override {
    if (GetNodeBlob()->lastSeq + 1 != context.seq) {
      child->OnTerminate(context, bt::Status::FAILURE);
      child->OnEnter(context);
    }
    return child->Tick(context);
  }
};

}  // namespace bt_cc_engine
