#include "builder/analyzer/node/control_analyzer.hpp"

#include <algorithm>
#include <string>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node_analyzer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ControlAnalyzer::analyze(
    const xml::Element& element, const ControlSpecification& specification) {
  const ControlParameters parameters = read_parameters(element, specification);
  if (element.children.empty()) fail(element, "<" + element.name + "> must have at least one child");

  auto out = std::make_unique<ir::Control>();
  out->name = element.name;
  out->location = element.location;
  out->kind = specification.kind;
  out->parameter = parameters.first;
  out->second_parameter = parameters.second;

  // Parallel のしきい値は 1 から子の数まで。範囲の外だと、決着が付かないか、子を tick する前に決まってしまう。
  // 子の数はこのあと変わらないので、ここで確定した値にする
  if (is_parallel(specification.kind)) {
    const int32_t child_count = (int32_t)element.children.size();
    const ParallelThresholds thresholds = parallel_thresholds(specification.kind, parameters.first, parameters.second, child_count);
    if (thresholds.success < 1 || thresholds.success > child_count || thresholds.failure < 1 || thresholds.failure > child_count) {
      fail(element, "<" + element.name + "> thresholds must be between 1 and the number of children (" + std::to_string(child_count) + ")");
    }

    out->parameter = thresholds.success;
    out->second_parameter = thresholds.failure;

    // Parallel は、失敗数が「子の数 - 成功のしきい値」を超えたら成功には届かないので、そこで Failure にする（BT.CPP と同じ）
    if (specification.kind == Kind::Parallel) out->second_parameter = std::min(thresholds.failure, child_count - thresholds.success + 1);
  }
  for (auto& child : element.children) out->children.push_back(NodeAnalyzer(context_).analyze(child));
  return out;
}

}  // namespace kodama::builder
