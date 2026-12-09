#pragma once
#include <bt.h>

namespace bt_cc_engine {

struct Running : bt::ActionNode {
  bt::Status Update(const bt::Context&) override { return bt::Status::RUNNING; }
};

}  // namespace bt_cc_engine
