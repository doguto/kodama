#pragma once
#include <bt.h>

namespace bt_cc_engine {

struct Noop : bt::ActionNode {
  bt::Status Update(const bt::Context&) override { return bt::Status::SUCCESS; }
};

}  // namespace bt_cc_engine
