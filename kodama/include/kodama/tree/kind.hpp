#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"

namespace kodama {

// Built-in node kinds. Everything but Leaf is executed by the runtime itself.
enum class Kind : uint8_t {
  Sequence,
  SequenceWithMemory,
  ReactiveSequence,
  Fallback,
  ReactiveFallback,
  Parallel,  // param = success threshold, param2 = failure threshold
  Inverter,
  ForceSuccess,
  ForceFailure,
  Repeat,  // param = cycles (-1 inf)
  Retry,   // param = attempts (-1 inf)
  Timeout, // param = msec
  Delay,   // param = msec
  KeepRunningUntilFailure,
  Leaf,
};

const char* kind_name(Kind k);

// exactly one child
constexpr bool is_decorator(Kind k) {
  switch (k) {
    case Kind::Inverter: case Kind::ForceSuccess: case Kind::ForceFailure: case Kind::Repeat:
    case Kind::Retry: case Kind::Timeout: case Kind::Delay: case Kind::KeepRunningUntilFailure:
      return true;
    default: return false;
  }
}
constexpr bool is_reactive(Kind k) { return k == Kind::ReactiveSequence || k == Kind::ReactiveFallback; }
// re-checked every tick while a descendant is running
constexpr bool is_checkpoint(Kind k) { return is_reactive(k) || k == Kind::Timeout; }
// only acts when a child finishes (Delay / KeepRunningUntilFailure may also wait at the top)
constexpr bool is_pass_through(Kind k) {
  switch (k) {
    case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: case Kind::Inverter:
    case Kind::ForceSuccess: case Kind::ForceFailure: case Kind::Repeat: case Kind::Retry:
    case Kind::KeepRunningUntilFailure: case Kind::Delay:
      return true;
    default: return false;
  }
}
// Sequence-like nodes go on while children return `cont` and stop at `stop`
constexpr Status cont_of(Kind k) {
  return (k == Kind::Fallback || k == Kind::ReactiveFallback) ? Status::Failure : Status::Success;
}
constexpr Status stop_of(Kind k) { return cont_of(k) == Status::Success ? Status::Failure : Status::Success; }

}  // namespace kodama
