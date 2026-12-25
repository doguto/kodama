#pragma once

namespace test {

// XML に書くノードの種類。テストの木を組み立てるのに使う
enum class Kind {
  Action,
  Script,
  Sequence,
  SequenceWithMemory,
  Fallback,
  Parallel,
  ParallelAll,
  IfElse,
  Switch,
  Inverter,
  ForceSuccess,
  ForceFailure,
  Repeat,
  Retry,
  Timeout,
  Delay,
  KeepRunningUntilFailure,
  If,
  While,
};

// XML のタグ
inline const char* tag_of(const Kind kind) {
  switch (kind) {
    case Kind::Action: return "Action";
    case Kind::Script: return "Script";
    case Kind::Sequence: return "Sequence";
    case Kind::SequenceWithMemory: return "SequenceWithMemory";
    case Kind::Fallback: return "Fallback";
    case Kind::Parallel: return "Parallel";
    case Kind::ParallelAll: return "ParallelAll";
    case Kind::IfElse: return "IfElse";
    case Kind::Switch: return "Switch";
    case Kind::Inverter: return "Inverter";
    case Kind::ForceSuccess: return "ForceSuccess";
    case Kind::ForceFailure: return "ForceFailure";
    case Kind::Repeat: return "Repeat";
    case Kind::Retry: return "Retry";
    case Kind::Timeout: return "Timeout";
    case Kind::Delay: return "Delay";
    case Kind::KeepRunningUntilFailure: return "KeepRunningUntilFailure";
    case Kind::If: return "If";
    case Kind::While: return "While";
  }
  return "?";
}

}  // namespace test
