#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace kodama {

// tick ループのスリープを他スレッドから早めに起こせるようにする。
class Waker {
 public:
  // 起こされたら true
  bool sleep(std::chrono::microseconds duration);

  // スレッドセーフ
  void wake();

 private:
  std::mutex mutex_;
  std::condition_variable condition_;
  bool woken_ = false;
};

}  // namespace kodama
