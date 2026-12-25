#include "builder/analyzer/node/control_analyzer.hpp"

#include <algorithm>
#include <cstdint>
#include <string>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/parallel.hpp"
#include "builder/ir/parallel_all.hpp"

namespace kodama::builder {

namespace {

// 子の数を返す
int32_t require_children(const xml::Element& element) {
  if (element.children.empty()) fail(element, "<" + element.name + "> must have at least one child");
  return (int32_t)element.children.size();
}

// しきい値の属性は >0: その数, <0: 子の数 + 値 + 1 (-1 == 全部), 0: 既定値
int32_t threshold_of(const int32_t count, const int32_t default_value, const int32_t child_count) {
  if (count > 0) return count;
  if (count < 0) return child_count + count + 1;
  return default_value;
}

// 範囲の外だと、決着が付かないか、子を tick する前に決まってしまう
void check_threshold(const xml::Element& element, const int32_t threshold, const int32_t child_count) {
  if (threshold >= 1 && threshold <= child_count) return;
  fail(element, "<" + element.name + "> thresholds must be between 1 and the number of children (" + std::to_string(child_count) + ")");
}

}  // namespace

std::unique_ptr<ir::Node> ControlAnalyzer::analyze(const xml::Element& element, const ir::ControlKind kind) const {
  check_attributes(element, {});
  require_children(element);

  return std::make_unique<ir::Control>(element.name, element.location, kind, NodeAnalyzer(context_).analyze_children(element));
}

// 子の数はこのあと変わらないので、しきい値はここで確定した値にする
std::unique_ptr<ir::Node> ControlAnalyzer::analyze_parallel(const xml::Element& element) const {
  int32_t success_count = 0;
  int32_t failure_count = 0;
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "success_count") success_count = require_integer(element, attribute_name, attribute_value);
    else if (attribute_name == "failure_count") failure_count = require_integer(element, attribute_name, attribute_value);
    else fail_unknown_attribute(element, attribute_name);
  }

  const int32_t child_count = require_children(element);
  const int32_t success_threshold = threshold_of(success_count, child_count, child_count);
  const int32_t failure_threshold = threshold_of(failure_count, 1, child_count);
  check_threshold(element, success_threshold, child_count);
  check_threshold(element, failure_threshold, child_count);

  // 失敗数が「子の数 - 成功のしきい値」を超えたら成功には届かないので、そこで Failure にする（BT.CPP と同じ）
  const int32_t reachable_failure_threshold = std::min(failure_threshold, child_count - success_threshold + 1);

  return std::make_unique<ir::Parallel>(
      element.name, element.location, success_threshold, reachable_failure_threshold, NodeAnalyzer(context_).analyze_children(element));
}

std::unique_ptr<ir::Node> ControlAnalyzer::analyze_parallel_all(const xml::Element& element) const {
  int32_t max_failures = 1;
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name != "max_failures") fail_unknown_attribute(element, attribute_name);
    max_failures = require_integer(element, attribute_name, attribute_value);
  }

  const int32_t child_count = require_children(element);
  const int32_t failure_threshold = threshold_of(max_failures, 1, child_count);
  check_threshold(element, failure_threshold, child_count);

  return std::make_unique<ir::ParallelAll>(
      element.name, element.location, failure_threshold, NodeAnalyzer(context_).analyze_children(element));
}

}  // namespace kodama::builder
