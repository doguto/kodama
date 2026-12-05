#include "builder/optimizer/node/control_optimizer.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <vector>

#include "builder/optimizer/condition_helper.hpp"
#include "builder/optimizer/node_optimizer.hpp"
#include "builder/optimizer/replace_node_helper.hpp"

namespace kodama::builder {

namespace {

using Children = std::vector<std::unique_ptr<ir::Node>>;

// 子を順に、止める結果が出るまで実行する制御ノード（Sequence 系・Fallback 系）
bool is_sequential(Kind kind) {
  switch (kind) {
    case Kind::Sequence:
    case Kind::SequenceWithMemory:
    case Kind::ReactiveSequence:
    case Kind::Fallback:
    case Kind::ReactiveFallback: return true;
    default: return false;
  }
}

void flatten_same_kind(Kind kind, Children& children) {
  auto same_kind = [&](const std::unique_ptr<ir::Node>& child) {
    auto* nested = ir::as<ir::Control>(*child);
    return nested && nested->kind == kind;
  };

  if (std::none_of(children.begin(), children.end(), same_kind)) return;

  Children flattened;
  for (auto& child : children) {
    if (!same_kind(child)) {
      flattened.push_back(std::move(child));
      continue;
    }

    auto& grandchildren = ir::as<ir::Control>(*child)->children;
    flattened.insert(flattened.end(), std::make_move_iterator(grandchildren.begin()), std::make_move_iterator(grandchildren.end()));
  }

  children = std::move(flattened);
}

void remove_constants(Kind kind, Children& children) {
  const Status continue_status = continue_status_of(kind);

  for (size_t index = 0; index < children.size();) {
    const std::optional<Status> constant = constant_status(*children[index]);

    if (constant == continue_status) {
      children.erase(children.begin() + (long)index);
      continue;
    }

    // 止める定数。後ろの子には届かない
    if (constant) {
      children.resize(index + 1);
      return;
    }

    index++;
  }
}

void merge_conditions(Kind kind, Children& children) {
  if (kind == Kind::SequenceWithMemory) return;

  const script::Operation operation = continue_status_of(kind) == Status::Success ? script::Operation::And : script::Operation::Or;

  for (size_t index = 0; index + 1 < children.size();) {
    const ir::Script* left = as_condition(*children[index]);
    const ir::Script* right = as_condition(*children[index + 1]);

    if (!left || !right) {
      index++;
      continue;
    }

    script::Expression merged;
    merged.operation = operation;
    merged.location = left->code->condition.location;
    merged.children.push_back(left->code->condition);
    merged.children.push_back(right->code->condition);

    children[index] = replace_with_condition_node(std::move(merged), *left);
    children.erase(children.begin() + (long)index + 1);
  }

  // 止める定数の前の <Condition> は、どちらの結果でも止める定数と同じ Status になる
  while (children.size() >= 2 && constant_status(*children.back()) && as_condition(*children[children.size() - 2])) {
    children.erase(children.end() - 2);
  }
}

bool returns_only_child(const ir::Control& control) {
  if (control.children.size() != 1) return false;
  if (is_sequential(control.kind)) return true;
  if (!is_parallel(control.kind)) return false;

  const ParallelThresholds thresholds = parallel_thresholds(control.kind, control.parameter, control.second_parameter, 1);
  return thresholds.success == 1 && thresholds.failure == 1;
}

}  // namespace

std::unique_ptr<ir::Node> ControlOptimizer::optimize(std::unique_ptr<ir::Control> node) const {
  for (auto& child : node->children) child = NodeOptimizer(catalog_).optimize(std::move(child));

  if (is_sequential(node->kind)) {
    flatten_same_kind(node->kind, node->children);
    remove_constants(node->kind, node->children);
    merge_conditions(node->kind, node->children);

    if (node->children.empty()) return replace_with_constant_node(continue_status_of(node->kind), *node);
  }

  if (returns_only_child(*node)) return std::move(node->children.front());
  return node;
}

}  // namespace kodama::builder
