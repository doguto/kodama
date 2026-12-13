#include "builder/kind.hpp"

namespace kodama::builder {

const char* kind_name(Kind kind) {
  switch (kind) {
    case Kind::Sequence: return "Sequence";
    case Kind::SequenceWithMemory: return "SequenceWithMemory";
    case Kind::Fallback: return "Fallback";
    case Kind::Parallel: return "Parallel";
    case Kind::ParallelAll: return "ParallelAll";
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
    case Kind::Switch: return "Switch";
    case Kind::IfElse: return "IfElse";
    case Kind::CustomDecorator: return "CustomDecorator";
    case Kind::CustomControl: return "CustomControl";
    case Kind::Action: return "Action";
    case Kind::Script: return "Script";
    case Kind::Constant: return "Constant";
    case Kind::SyncSequence: return "SyncSequence";
    case Kind::SyncFallback: return "SyncFallback";
  }
  return "?";
}

}  // namespace kodama::builder
