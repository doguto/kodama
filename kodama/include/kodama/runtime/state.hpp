#pragma once
#include <cstdint>
#include <vector>

#include "kodama/core/status.hpp"

namespace kodama {

// Tree インスタンスのノードごとの実行状態（インデックスは TreeDef::nodes と同じ）。
struct NodeState {
  std::vector<Status> status;                // 直近の結果（トレース・状態確認専用）
  std::vector<uint32_t> cursor;              // Sequence/Fallback: 次に入る子, Reactive: 実行中の子, 0 = なし
  std::vector<int64_t> loop_count;           // Repeat / Retry: 完了した回数
  std::vector<uint8_t> delay_done;           // Delay: 待機を終えて子に入った
  std::vector<Clock::time_point> deadline;   // Timeout / Delay
  std::vector<uint8_t> par_done;             // Parallel の子: 0 実行中, 1 成功, 2 失敗

  void reset(size_t n) {
    status.assign(n, Status::Idle);
    cursor.assign(n, 0);
    loop_count.assign(n, 0);
    delay_done.assign(n, 0);
    deadline.assign(n, {});
    par_done.assign(n, 0);
  }
};

}  // namespace kodama
