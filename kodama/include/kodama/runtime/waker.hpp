#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace kodama {

// tick ループのスリープを他スレッドから早めに起こせるようにする。
class Waker {
 public:
  bool sleep(std::chrono::microseconds d);  // 起こされたら true
  void wake();                              // スレッドセーフ

 private:
  std::mutex mu_;
  std::condition_variable cv_;
  bool woken_ = false;
};

}  // namespace kodama
