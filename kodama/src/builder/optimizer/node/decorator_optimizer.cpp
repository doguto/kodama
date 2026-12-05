#include "builder/optimizer/node/decorator_optimizer.hpp"

#include <optional>

#include "builder/optimizer/condition_helper.hpp"
#include "builder/optimizer/node_optimizer.hpp"
#include "builder/optimizer/replace_node_helper.hpp"

namespace kodama::builder {

namespace {

// 子の Status を Success / Failure だけ付け替え、Running はそのまま返すデコレータ
bool is_status_mapping(Kind kind) { return kind == Kind::Inverter || kind == Kind::ForceSuccess || kind == Kind::ForceFailure; }

// 子の結果をそのまま返す
bool is_transparent(const ir::Decorator& decorator) {
  switch (decorator.kind) {
    case Kind::Repeat:
    case Kind::Retry: return decorator.parameter == 1;
    case Kind::Delay: return decorator.parameter <= 0;
    default: return false;
  }
}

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

// outer(inner(x)) を1つの付け替えにする
std::unique_ptr<ir::Node> fuse(const ir::Decorator& outer, std::unique_ptr<ir::Node> inner_node) {
  auto& inner = static_cast<ir::Decorator&>(*inner_node);
  const StatusMap outer_map = map_of(outer.kind), inner_map = map_of(inner.kind);
  const std::optional<Kind> fused = kind_of({outer_map(inner_map.on_success), outer_map(inner_map.on_failure)});

  if (!fused) return std::move(inner.child);

  inner.kind = *fused;
  return inner_node;
}

// 付け替えを <Condition> に含める
std::unique_ptr<ir::Node> apply_to_condition(const ir::Decorator& decorator, const ir::Script& condition) {
  if (decorator.kind != Kind::Inverter) {
    return replace_with_constant_node(decorator.kind == Kind::ForceSuccess ? Status::Success : Status::Failure, decorator);
  }

  script::Expression negation;
  negation.operation = script::Operation::Not;
  negation.location = condition.code->condition.location;
  negation.children.push_back(condition.code->condition);
  return replace_with_condition_node(std::move(negation), condition);
}

}  // namespace

std::unique_ptr<ir::Node> DecoratorOptimizer::optimize(std::unique_ptr<ir::Decorator> node) const {
  node->child = NodeOptimizer(catalog_).optimize(std::move(node->child));

  if (is_transparent(*node)) return std::move(node->child);
  if (node->kind == Kind::Timeout && node->parameter <= 0) return replace_with_constant_node(Status::Failure, *node);
  if (!is_status_mapping(node->kind)) return node;

  if (const std::optional<Status> constant = constant_status(*node->child)) return replace_with_constant_node(map_of(node->kind)(*constant), *node);
  if (const ir::Script* condition = as_condition(*node->child)) return apply_to_condition(*node, *condition);

  auto* inner = ir::as<ir::Decorator>(*node->child);
  if (inner && is_status_mapping(inner->kind)) return fuse(*node, std::move(node->child));

  return node;
}

}  // namespace kodama::builder
