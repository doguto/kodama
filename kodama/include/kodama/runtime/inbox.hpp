#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"

namespace kodama {

// Mutations posted from other threads, applied on the tick thread.
class Inbox {
 public:
  using Fn = std::function<void(Blackboard&)>;
  void post(Fn f);  // thread-safe
  void drain(Blackboard& bb) {
    if (nonempty_.load(std::memory_order_acquire)) drain_slow(bb);
  }

 private:
  void drain_slow(Blackboard& bb);
  std::mutex mu_;
  std::vector<Fn> q_;
  std::atomic<bool> nonempty_{ false };
};

}  // namespace kodama
