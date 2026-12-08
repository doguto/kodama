#pragma once
#include <bt.h>

#include <cstdint>
#include <string>

namespace bt_cc_engine {

// goal へ ticks tick かけて移動する
struct MoveTo : bt::ActionNode {
  struct Blob : bt::NodeBlob {
    int64_t elapsed = 0;
  };

  MoveTo(std::string goal, int64_t ticks) : goal(std::move(goal)), ticks(ticks) {}
  std::string goal;
  int64_t ticks;
  std::string target;

  bt::NodeBlob* GetNodeBlob() const override { return GetNodeBlobHelper<Blob>(); }

  bt::Status Update(const bt::Context& context) override {
    Blob* blob = GetNodeBlobHelper<Blob>();
    // bt.cc には halt がないので、中断されて前の tick に tick されなかったときは最初からやり直す
    if (blob->lastSeq + 1 != context.seq || blob->elapsed == 0) {
      target = goal;
      blob->elapsed = 0;
    }
    if (++blob->elapsed < ticks) return bt::Status::RUNNING;
    blob->elapsed = 0;
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine
