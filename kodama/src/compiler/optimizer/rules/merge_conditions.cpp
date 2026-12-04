#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

namespace {

// 失敗した子から再開する SequenceWithMemory では、前の条件を評価し直さないので対象外
bool merges_conditions(Kind kind) { return is_sequential(kind) && kind != Kind::SequenceWithMemory; }

}  // namespace

bool MergeConditions::apply(std::unique_ptr<ir::Node>& node) {
  auto* control = as<ir::Control>(*node);
  if (!control || !merges_conditions(control->kind)) return false;

  // Sequence 系は全部が真のとき、Fallback 系はどれかが真のときに続行する
  const script::Operation operation =
      continue_status_of(control->kind) == Status::Success ? script::Operation::And : script::Operation::Or;

  auto& children = control->children;
  bool changed = false;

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

    children[index] = make_condition(std::move(merged), *left);
    children.erase(children.begin() + (long)index + 1);
    changed = true;
  }

  return changed;
}

}  // namespace kodama::rules
