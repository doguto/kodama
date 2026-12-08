#pragma once
#include <bt.h>

namespace bt_cc_engine {

// Success と Failure を交互に返す
struct Alternate : bt::ConditionNode {
  bool succeeded = false;

  bool Check(const bt::Context&) override { return succeeded = !succeeded; }
};

}  // namespace bt_cc_engine
