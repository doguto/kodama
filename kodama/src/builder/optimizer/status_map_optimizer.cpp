#include "builder/optimizer/status_map_optimizer.hpp"

#include <optional>

#include "builder/ir/constant.hpp"
#include "builder/ir/decorator.hpp"
#include "core/as.hpp"

namespace kodama::builder {

using ir::DecoratorKind;

namespace {

// 子の Status を Success / Failure だけ付け替え、Running はそのまま返すデコレータ
bool is_status_mapping(DecoratorKind kind) { return kind != DecoratorKind::KeepRunningUntilFailure; }

// 子の Success / Failure をそれぞれ何に付け替えるか
struct StatusMap {
  Status on_success;
  Status on_failure;

  Status operator()(Status status) const { return status == Status::Success ? on_success : on_failure; }
};

StatusMap map_of(DecoratorKind kind) {
  switch (kind) {
    case DecoratorKind::Inverter: return {Status::Failure, Status::Success};
    case DecoratorKind::ForceSuccess: return {Status::Success, Status::Success};
    default: return {Status::Failure, Status::Failure};  // ForceFailure
  }
}

// 恒等なら nullopt
std::optional<DecoratorKind> kind_of(StatusMap map) {
  if (map.on_success == Status::Success && map.on_failure == Status::Failure) return std::nullopt;
  if (map.on_success == Status::Failure && map.on_failure == Status::Success) return DecoratorKind::Inverter;
  return map.on_success == Status::Success ? DecoratorKind::ForceSuccess : DecoratorKind::ForceFailure;
}

}  // namespace

bool StatusMapOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* outer = as<ir::Decorator>(*node);
  if (!outer || !is_status_mapping(outer->kind)) return false;

  const StatusMap outer_map = map_of(outer->kind);

  if (auto* constant = as<ir::Constant>(*outer->child)) {
    node = std::make_unique<ir::Constant>(outer->name, outer->location, outer_map(constant->status));
    return true;
  }

  auto* inner = as<ir::Decorator>(*outer->child);
  if (!inner || !is_status_mapping(inner->kind)) return false;

  // outer(inner(x)) を1つの付け替えにする
  const StatusMap inner_map = map_of(inner->kind);
  const std::optional<DecoratorKind> fused = kind_of({outer_map(inner_map.on_success), outer_map(inner_map.on_failure)});

  if (!fused) {
    node = std::move(inner->child);
    return true;
  }

  inner->kind = *fused;
  node = std::move(outer->child);
  return true;
}

}  // namespace kodama::builder
