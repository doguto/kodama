#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"

namespace kodama::builder {

enum class Kind : uint8_t {
  Sequence,
  SequenceWithMemory,
  Fallback,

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

  // 子に入るときだけ条件を評価する。second_parameter = 条件が偽のときの Status
  If,

  // 子が Running の間も毎 tick 条件を評価し、偽になったら子を halt する。second_parameter = 条件が偽のときの Status
  While,

  // parameter 個の case の条件を、子に入るときだけ評価する。最後の子は default
  Switch,

  // 条件を子に入るときだけ評価し、真なら 1 番目、偽なら 2 番目の子
  IfElse,

  CustomDecorator,

  // 登録された、子を1つ以上持つノード
  CustomControl,

  // 登録された Action。1 tick に1つだけ tick() される
  Action,

  // Script。黒板のほかに作用せず、すぐ終わるので Action に数えない
  Script,

  // 最適化でできた定数。いつも同じ Status を返し、Action に数えない
  Constant,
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
    case Kind::If:
    case Kind::While:
    case Kind::CustomDecorator:
      return true;
    default:
      return false;
  }
}

// 子は1つ以上。デコレータ・葉でなければ制御ノード
constexpr bool is_control(Kind kind) {
  switch (kind) {
    case Kind::Sequence:
    case Kind::SequenceWithMemory:
    case Kind::Fallback:
    case Kind::Parallel:
    case Kind::ParallelAll:
    case Kind::Switch:
    case Kind::IfElse:
    case Kind::CustomControl:
      return true;
    default:
      return false;
  }
}

constexpr bool is_parallel(Kind kind) { return kind == Kind::Parallel || kind == Kind::ParallelAll; }

// 子を順に、止める結果が出るまで実行する制御ノード
constexpr bool is_sequential(Kind kind) { return kind == Kind::Sequence || kind == Kind::SequenceWithMemory || kind == Kind::Fallback; }

// 子を順に、止める結果が出るまで実行する（Sequence 系・Fallback）。子がこれを返す間は続け、逆の結果で止まる
constexpr Status continue_status_of(Kind kind) { return kind == Kind::Fallback ? Status::Failure : Status::Success; }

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
  return {threshold(parameter, child_count), threshold(second_parameter, 1)};
}

}  // namespace kodama::builder
