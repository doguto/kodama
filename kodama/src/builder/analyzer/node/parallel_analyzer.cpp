#include "builder/analyzer/node/parallel_analyzer.hpp"

#include <algorithm>
#include <cstdint>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/parallel.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ParallelAnalyzer::analyze(const xml::Element& element) const {
  int32_t success_count = 0;
  int32_t failure_count = 0;
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "success_count") success_count = require_integer(element, attribute_name, attribute_value);
    else if (attribute_name == "failure_count") failure_count = require_integer(element, attribute_name, attribute_value);
    else fail_unknown_attribute(element, attribute_name);
  }

  // 子の数はこのあと変わらないので、しきい値はここで確定した値にする
  const int32_t child_count = require_children(element);
  const int32_t success_threshold = resolve_threshold(element, success_count, child_count);
  const int32_t failure_threshold = resolve_threshold(element, failure_count, 1);

  // 失敗数が「子の数 - 成功のしきい値」を超えたら成功には届かないので、そこで Failure にする（BT.CPP と同じ）
  const int32_t reachable_failure_threshold = std::min(failure_threshold, child_count - success_threshold + 1);

  return std::make_unique<ir::Parallel>(
      element.name, element.location, success_threshold, reachable_failure_threshold, NodeAnalyzer(context_).analyze_children(element));
}

}  // namespace kodama::builder
