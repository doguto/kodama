#include <optional>

#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

namespace {

// 子の Success / Failure をそれぞれ何に付け替えるか
struct StatusMap {
  Status on_success;
  Status on_failure;

  Status operator()(Status status) const { return status == Status::Success ? on_success : on_failure; }
};

StatusMap map_of(Kind kind) {
  switch (kind) {
    case Kind::Inverter: return {Status::Failure, Status::Success};
    case Kind::ForceSuccess: return {Status::Success, Status::Success};
    default: return {Status::Failure, Status::Failure};  // ForceFailure
  }
}

// 恒等なら nullopt
std::optional<Kind> kind_of(StatusMap map) {
  if (map.on_success == Status::Success && map.on_failure == Status::Failure) return std::nullopt;
  if (map.on_success == Status::Failure && map.on_failure == Status::Success) return Kind::Inverter;
  return map.on_success == Status::Success ? Kind::ForceSuccess : Kind::ForceFailure;
}

}  // namespace

bool FuseStatusDecorators::apply(std::unique_ptr<ir::Node>& node) {
  auto* outer = as<ir::Decorator>(*node);
  if (!outer || !is_status_mapping(outer->kind)) return false;

  auto* inner = as<ir::Decorator>(*outer->child);
  if (!inner || !is_status_mapping(inner->kind)) return false;

  const StatusMap outer_map = map_of(outer->kind), inner_map = map_of(inner->kind);
  const std::optional<Kind> fused = kind_of({outer_map(inner_map.on_success), outer_map(inner_map.on_failure)});

  if (fused) {
    inner->kind = *fused;
    node = std::move(outer->child);
  } else {
    node = std::move(inner->child);
  }

  return true;
}

}  // namespace kodama::rules
