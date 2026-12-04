#pragma once
#include <memory>
#include <optional>

#include "compiler/ir.hpp"
#include "kodama/core/status.hpp"

namespace kodama::rules {

using ir::as;

// 子を順に、止める結果が出るまで実行する制御ノード（Sequence 系・Fallback 系）
constexpr bool is_sequential(Kind kind) {
  switch (kind) {
    case Kind::Sequence:
    case Kind::SequenceWithMemory:
    case Kind::ReactiveSequence:
    case Kind::Fallback:
    case Kind::ReactiveFallback:
      return true;
    default:
      return false;
  }
}

// 子の Status を Success / Failure だけ付け替え、Running はそのまま返すデコレータ
constexpr bool is_status_mapping(Kind kind) {
  return kind == Kind::Inverter || kind == Kind::ForceSuccess || kind == Kind::ForceFailure;
}

// <Condition>。副作用がなく、Running を返さない
ir::Script* as_condition(ir::Node& node);
const ir::Script* as_condition(const ir::Node& node);

// 条件がリテラルの <Condition> なら、いつも返す Status
std::optional<Status> constant_status(const ir::Node& node);

// origin の名前と位置で、condition を評価する <Condition> を作る
std::unique_ptr<ir::Node> make_condition(script::Expression condition, const ir::Node& origin);

// origin の名前と位置で、いつも status を返す <Condition> を作る
std::unique_ptr<ir::Node> make_constant(Status status, const ir::Node& origin);

}  // namespace kodama::rules
