#include "builder/ir/decorator.hpp"

namespace kodama::builder::ir {

const char* kind_name(const DecoratorKind kind) {
  switch (kind) {
    case DecoratorKind::Inverter: return "Inverter";
    case DecoratorKind::ForceSuccess: return "ForceSuccess";
    case DecoratorKind::ForceFailure: return "ForceFailure";
    case DecoratorKind::KeepRunningUntilFailure: return "KeepRunningUntilFailure";
  }
  return "?";
}

}  // namespace kodama::builder::ir
