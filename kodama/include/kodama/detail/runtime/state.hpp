#pragma once
#include <cstdint>
#include <vector>

#include "kodama/core/status.hpp"

namespace kodama {

// Tree インスタンスのノードごとの実行状態（インデックスは TreeDefinition::nodes と同じ）。
struct NodeState {
  // 直近の結果（トレース・状態確認専用）
  std::vector<Status> status;

  // Sequence/Fallback: 次に入る子, Reactive: 実行中の子, 0 = なし
  std::vector<uint32_t> cursor;

  // Repeat / Retry: 完了した回数
  std::vector<int64_t> loop_count;

  // Delay: 待機を終えて子に入った
  std::vector<uint8_t> delay_done;

  // Timeout / Delay
  std::vector<Clock::time_point> deadline;

  // Parallel の子: 0 実行中, 1 成功, 2 失敗
  std::vector<uint8_t> parallel_done;

  void reset(size_t node_count) {
    status.assign(node_count, Status::Idle);
    cursor.assign(node_count, 0);
    loop_count.assign(node_count, 0);
    delay_done.assign(node_count, 0);
    deadline.assign(node_count, {});
    parallel_done.assign(node_count, 0);
  }
};

}  // namespace kodama
