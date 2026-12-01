#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace kodama {

// Lets the tick loop sleep and other threads wake it up early.
class Waker {
 public:
  bool sleep(std::chrono::microseconds d);  // true if woken
  void wake();                              // thread-safe

 private:
  std::mutex mu_;
  std::condition_variable cv_;
  bool woken_ = false;
};

}  // namespace kodama
