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

  // parameter = 成功閾値, second_parameter = 失敗閾値
  Parallel,

  // 全部の子の終了を待つ。parameter = 失敗の上限
  ParallelAll,

  Inverter,
  ForceSuccess,
  ForceFailure,

  // parameter = 回数 (-1 で無限)
  Repeat,

  // parameter = 試行回数 (-1 で無限)
  Retry,

  // parameter = ミリ秒
  Timeout,
  Delay,

  KeepRunningUntilFailure,

  // leaf = 条件の葉, second_parameter = 条件が偽のときの Status
  Precondition,

  // leaf から parameter 個 = 各 case の条件の葉。最後の子は default
  Switch,

  // leaf = 条件の葉。子を始めるときだけ評価し、真なら 1 番目、偽なら 2 番目の子
  IfElse,

  // leaf = 独自デコレータ
  CustomDecorator,

  Leaf,
};

const char* kind_name(Kind kind);

// 子はちょうど1つ
constexpr bool is_decorator(Kind kind) {
  switch (kind) {
    case Kind::Inverter:
    case Kind::ForceSuccess:
    case Kind::ForceFailure:
    case Kind::Repeat:
    case Kind::Retry:
    case Kind::Timeout:
    case Kind::Delay:
    case Kind::KeepRunningUntilFailure:
    case Kind::Precondition:
    case Kind::CustomDecorator:
      return true;
    default:
      return false;
  }
}

constexpr bool is_reactive(Kind kind) { return kind == Kind::ReactiveSequence || kind == Kind::ReactiveFallback; }

// 子孫が実行中の間、毎 tick 再検査する
constexpr bool is_checkpoint(Kind kind) { return is_reactive(kind) || kind == Kind::Timeout || kind == Kind::Switch; }

constexpr bool is_parallel(Kind kind) { return kind == Kind::Parallel || kind == Kind::ParallelAll; }

// 子が終了したときだけ動作する（Delay / KeepRunningUntilFailure は先端で待機することもある）
constexpr bool is_pass_through(Kind kind) {
  switch (kind) {
    case Kind::Sequence:
    case Kind::SequenceWithMemory:
    case Kind::Fallback:
    case Kind::Inverter:
    case Kind::ForceSuccess:
    case Kind::ForceFailure:
    case Kind::Repeat:
    case Kind::Retry:
    case Kind::KeepRunningUntilFailure:
    case Kind::Delay:
    case Kind::Precondition:
    case Kind::Switch:
    case Kind::IfElse:
      return true;
    default:
      return false;
  }
}

// Sequence 系ノードは子がこれを返す間は続行し、stop_of で停止する
constexpr Status continue_status_of(Kind kind) {
  return (kind == Kind::Fallback || kind == Kind::ReactiveFallback) ? Status::Failure : Status::Success;
}

constexpr Status stop_of(Kind kind) { return continue_status_of(kind) == Status::Success ? Status::Failure : Status::Success; }

struct ParallelThresholds {
  int32_t success;
  int32_t failure;
};

// Parallel / ParallelAll の成功・失敗の閾値。パラメータは >0: その数, <0: 子の数 + 値 + 1 (-1 == 全部), 0: 既定値
constexpr ParallelThresholds parallel_thresholds(Kind kind, int32_t parameter, int32_t second_parameter, int32_t child_count) {
  auto threshold = [child_count](int32_t value, int32_t default_value) {
    if (value > 0) return value;
    if (value < 0) return child_count + value + 1;
    return default_value;
  };

  // ParallelAll は全部終わるまで待つ
  if (kind == Kind::ParallelAll) return {child_count, threshold(parameter, 1)};

  // 失敗数が「子の数 - 成功のしきい値」を超えたら成功には届かないので、そこで Failure にする（BT.CPP と同じ）
  const int32_t success = threshold(parameter, child_count);
  const int32_t failure = threshold(second_parameter, 1);
  const int32_t unreachable = child_count - success + 1;
  return {success, failure < unreachable ? failure : unreachable};
}

}  // namespace kodama
