#include "kodama/detail/runtime/waker.hpp"

namespace kodama {

bool Waker::sleep(std::chrono::microseconds duration) {
  std::unique_lock lock(mutex_);
  bool woken = condition_.wait_for(lock, duration, [&] { return woken_; });
  woken_ = false;
  return woken;
}

void Waker::wake() {
  {
    std::lock_guard lock(mutex_);
    woken_ = true;
  }
  condition_.notify_one();
}

}  // namespace kodama
