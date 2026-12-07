#include "builder/optimizer/status_map_optimizer.hpp"

#include <optional>

#include "builder/optimizer/replace_node_helper.hpp"

namespace kodama::builder {

namespace {

// 子の Status を Success / Failure だけ付け替え、Running はそのまま返すデコレータ
bool is_status_mapping(Kind kind) { return kind == Kind::Inverter || kind == Kind::ForceSuccess || kind == Kind::ForceFailure; }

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

bool StatusMapOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* outer = ir::as<ir::Decorator>(*node);
  if (!outer || !is_status_mapping(outer->kind)) return false;

  const StatusMap outer_map = map_of(outer->kind);

  if (const std::optional<Status> constant = constant_status(*outer->child)) {
    node = replace_with_constant_node(outer_map(*constant), *outer);
    return true;
  }

  auto* inner = ir::as<ir::Decorator>(*outer->child);
  if (!inner || !is_status_mapping(inner->kind)) return false;

  // outer(inner(x)) を1つの付け替えにする
  const StatusMap inner_map = map_of(inner->kind);
  const std::optional<Kind> fused = kind_of({outer_map(inner_map.on_success), outer_map(inner_map.on_failure)});

  if (!fused) {
    node = std::move(inner->child);
    return true;
  }

  inner->kind = *fused;
  node = std::move(outer->child);
  return true;
}

}  // namespace kodama::builder
