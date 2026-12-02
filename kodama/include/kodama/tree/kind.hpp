#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"

namespace kodama {

// Leaf 以外はランタイム自身が実行する。
enum class Kind : uint8_t {
  Sequence,
  SequenceWithMemory,
  ReactiveSequence,
  Fallback,
  ReactiveFallback,
  Parallel,  // param = 成功閾値, param2 = 失敗閾値
  ParallelAll,  // 全部の子の終了を待つ。param = 失敗の上限
  Inverter,
  ForceSuccess,
  ForceFailure,
  Repeat,  // param = 回数 (-1 で無限)
  Retry,   // param = 試行回数 (-1 で無限)
  Timeout, // param = ミリ秒
  Delay,   // param = ミリ秒
  KeepRunningUntilFailure,
  Precondition,  // leaf = 条件の葉, param2 = 条件が偽のときの Status
  Switch,        // leaf から param 個 = 各 case の条件の葉。最後の子は default
  Decorator,     // leaf = 独自デコレータ
  Leaf,
};

const char* kind_name(Kind k);

// 子はちょうど1つ
constexpr bool is_decorator(Kind k) {
  switch (k) {
    case Kind::Inverter: case Kind::ForceSuccess: case Kind::ForceFailure: case Kind::Repeat:
    case Kind::Retry: case Kind::Timeout: case Kind::Delay: case Kind::KeepRunningUntilFailure:
    case Kind::Precondition: case Kind::Decorator:
      return true;
    default: return false;
  }
}
constexpr bool is_reactive(Kind k) { return k == Kind::ReactiveSequence || k == Kind::ReactiveFallback; }
// 子孫が実行中の間、毎 tick 再検査する
constexpr bool is_checkpoint(Kind k) { return is_reactive(k) || k == Kind::Timeout || k == Kind::Switch; }
constexpr bool is_parallel(Kind k) { return k == Kind::Parallel || k == Kind::ParallelAll; }
// 子が終了したときだけ動作する（Delay / KeepRunningUntilFailure は先端で待機することもある）
constexpr bool is_pass_through(Kind k) {
  switch (k) {
    case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: case Kind::Inverter:
    case Kind::ForceSuccess: case Kind::ForceFailure: case Kind::Repeat: case Kind::Retry:
    case Kind::KeepRunningUntilFailure: case Kind::Delay: case Kind::Precondition: case Kind::Switch:
      return true;
    default: return false;
  }
}
// Sequence 系ノードは子が `cont` を返す間は続行し、`stop` で停止する
constexpr Status cont_of(Kind k) {
  return (k == Kind::Fallback || k == Kind::ReactiveFallback) ? Status::Failure : Status::Success;
}
constexpr Status stop_of(Kind k) { return cont_of(k) == Status::Success ? Status::Failure : Status::Success; }

}  // namespace kodama
