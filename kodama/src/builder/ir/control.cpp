#include "builder/ir/control.hpp"

namespace kodama::builder::ir {

const char* kind_name(const ControlKind kind) {
  switch (kind) {
    case ControlKind::Sequence: return "Sequence";
    case ControlKind::SequenceWithMemory: return "SequenceWithMemory";
    case ControlKind::Fallback: return "Fallback";
    case ControlKind::SyncSequence: return "SyncSequence";
    case ControlKind::SyncFallback: return "SyncFallback";
  }
  return "?";
}

}  // namespace kodama::builder::ir
