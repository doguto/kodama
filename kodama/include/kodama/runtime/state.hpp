#pragma once
#include <cstdint>
#include <vector>

#include "kodama/core/status.hpp"

namespace kodama {

// Per-node execution state of one Tree instance (indexed like TreeDef::nodes).
struct NodeState {
  std::vector<Status> status;                // last result (tracing / inspection only)
  std::vector<uint32_t> cursor;              // Sequence/Fallback: child to enter; Reactive: running child; 0 = none
  std::vector<int64_t> loop_count;           // Repeat / Retry: completed cycles
  std::vector<uint8_t> delay_done;           // Delay: wait finished, child entered
  std::vector<Clock::time_point> deadline;   // Timeout / Delay
  std::vector<uint8_t> par_done;             // child of a Parallel: 0 running, 1 success, 2 failure

  void reset(size_t n) {
    status.assign(n, Status::Idle);
    cursor.assign(n, 0);
    loop_count.assign(n, 0);
    delay_done.assign(n, 0);
    deadline.assign(n, {});
    par_done.assign(n, 0);
  }
};

}  // namespace kodama
