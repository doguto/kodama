#pragma once
#include <bt.h>

#include <cstdint>

namespace bt_cc_engine {

// 入ってから limit 回目の tick で Success
struct Counter : bt::ActionNode {
  struct Blob : bt::NodeBlob {
    int64_t count = 0;
  };

  explicit Counter(int64_t limit) : limit(limit) {}
  int64_t limit;

  bt::NodeBlob* GetNodeBlob() const override { return GetNodeBlobHelper<Blob>(); }

  bt::Status Update(const bt::Context& context) override {
    Blob* blob = GetNodeBlobHelper<Blob>();
    // bt.cc には halt がないので、中断されて前の tick に tick されなかったときは最初から数え直す
    if (blob->lastSeq + 1 != context.seq) blob->count = 0;
    return ++blob->count >= limit ? bt::Status::SUCCESS : bt::Status::RUNNING;
  }
};

}  // namespace bt_cc_engine
