#include "kodama/runtime/waker.hpp"

namespace kodama {

bool Waker::sleep(std::chrono::microseconds d) {
  std::unique_lock lk(mu_);
  bool r = cv_.wait_for(lk, d, [&] { return woken_; });
  woken_ = false;
  return r;
}

void Waker::wake() {
  {
    std::lock_guard lk(mu_);
    woken_ = true;
  }
  cv_.notify_one();
}

}  // namespace kodama
