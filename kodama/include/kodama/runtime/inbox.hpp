#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"

namespace kodama {

// 他スレッドから post された変更を tick スレッドで適用する。
class Inbox {
 public:
  using Fn = std::function<void(Blackboard&)>;
  void post(Fn f);  // スレッドセーフ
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
