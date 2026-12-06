#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"

namespace kodama {

// ブラックボードは tick スレッド専用なので、他スレッドからの変更は post させて tick スレッドで適用する。
class Inbox {
 public:
  using Function = std::function<void(Blackboard&)>;

  // スレッドセーフ
  void post(Function function);

  // hpp: 毎 tick 呼ばれる。空のときに mutex を取らないよう、先に atomic で確かめる
  void drain(Blackboard& blackboard) {
    if (nonempty_.load(std::memory_order_acquire)) drain_slow(blackboard);
  }

 private:
  void drain_slow(Blackboard& blackboard);

  std::mutex mutex_;
  std::vector<Function> queue_;
  std::atomic<bool> nonempty_{false};
};

}  // namespace kodama
