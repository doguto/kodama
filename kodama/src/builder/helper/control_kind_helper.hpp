#pragma once
#include "builder/kind.hpp"

namespace kodama::builder {

// 子を順に、止める結果が出るまで実行する制御ノード（Sequence / SequenceWithMemory / Fallback）
constexpr bool is_sequential(Kind kind) { return kind == Kind::Sequence || kind == Kind::SequenceWithMemory || kind == Kind::Fallback; }

}  // namespace kodama::builder
