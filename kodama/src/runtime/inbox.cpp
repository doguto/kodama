#include "kodama/detail/runtime/inbox.hpp"

namespace kodama {

void Inbox::post(Function function) {
  std::lock_guard lock(mutex_);
  queue_.push_back(std::move(function));
  nonempty_.store(true, std::memory_order_release);
}

void Inbox::drain_slow(Blackboard& blackboard) {
  std::vector<Function> queue;
  {
    std::lock_guard lock(mutex_);
    queue.swap(queue_);
    nonempty_.store(false, std::memory_order_relaxed);
  }

  for (auto& function : queue) function(blackboard);
}

}  // namespace kodama
