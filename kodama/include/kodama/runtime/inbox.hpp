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
  using Function = std::function<void(Blackboard&)>;
  void post(Function function);  // スレッドセーフ
  void drain(Blackboard& blackboard) {
    if (nonempty_.load(std::memory_order_acquire)) drain_slow(blackboard);
  }

 private:
  void drain_slow(Blackboard& blackboard);
  std::mutex mutex_;
  std::vector<Function> queue_;
  std::atomic<bool> nonempty_{ false };
};

}  // namespace kodama
