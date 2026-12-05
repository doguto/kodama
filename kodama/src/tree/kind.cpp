#include "kodama/detail/tree/kind.hpp"

namespace kodama {

const char* kind_name(Kind kind) {
  switch (kind) {
    case Kind::Sequence: return "Sequence";
    case Kind::SequenceWithMemory: return "SequenceWithMemory";
    case Kind::ReactiveSequence: return "ReactiveSequence";
    case Kind::Fallback: return "Fallback";
    case Kind::ReactiveFallback: return "ReactiveFallback";
    case Kind::Parallel: return "Parallel";
    case Kind::Inverter: return "Inverter";
    case Kind::ForceSuccess: return "ForceSuccess";
    case Kind::ForceFailure: return "ForceFailure";
    case Kind::Repeat: return "Repeat";
    case Kind::Retry: return "Retry";
    case Kind::Timeout: return "Timeout";
    case Kind::Delay: return "Delay";
    case Kind::KeepRunningUntilFailure: return "KeepRunningUntilFailure";
    case Kind::Precondition: return "Precondition";
    case Kind::ParallelAll: return "ParallelAll";
    case Kind::Switch: return "Switch";
    case Kind::IfElse: return "IfElse";
    case Kind::CustomDecorator: return "CustomDecorator";
    case Kind::Leaf: return "Leaf";
  }
  return "?";
}

}  // namespace kodama
