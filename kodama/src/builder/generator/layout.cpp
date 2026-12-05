#include "builder/generator/layout.hpp"

#include <algorithm>

namespace kodama::builder {

void compute_layout(TreeDefinition& definition) {
  const uint32_t node_count = (uint32_t)definition.size();

  // 根からリーフまでの最長チェーンが、どの strand の長さの上限にもなる
  std::vector<uint32_t> depth(node_count, 1);
  definition.max_depth = 0;

  for (uint32_t index = 0; index < node_count; index++) {
    const uint32_t end = definition.nodes[index].end;
    for (uint32_t child = definition.first_child(index); child < end; child = definition.next_sibling(child)) {
      depth[child] = depth[index] + 1;
    }

    definition.max_depth = std::max(definition.max_depth, depth[index]);
  }

  // strand の配置: [0] メイン, Reactive* ごとに作業用1本, Parallel の子ごとに1本
  definition.parallel_success_threshold.assign(node_count, 0);
  definition.parallel_failure_threshold.assign(node_count, 0);
  definition.reactive_scratch.assign(node_count, 0);
  definition.parallel_strands.assign(node_count, 0);

  uint32_t strands = 1;
  for (uint32_t index = 0; index < node_count; index++) {
    const Node& node = definition.nodes[index];

    if (is_reactive(node.kind)) definition.reactive_scratch[index] = strands++;
    if (node.kind == Kind::CustomDecorator) definition.parallel_strands[index] = strands++;

    if (is_parallel(node.kind)) {
      const int32_t total = (int32_t)definition.child_count(index);
      const ParallelThresholds thresholds = parallel_thresholds(node.kind, node.parameter, node.second_parameter, total);
      definition.parallel_success_threshold[index] = thresholds.success;
      definition.parallel_failure_threshold[index] = thresholds.failure;

      // Parallel は、失敗数が「子の数 - 成功のしきい値」を超えたら成功には届かないので、そこで Failure にする（BT.CPP と同じ）
      if (node.kind == Kind::Parallel) {
        definition.parallel_failure_threshold[index] = std::min(thresholds.failure, total - thresholds.success + 1);
      }

      definition.parallel_strands[index] = strands;
      strands += (uint32_t)total;
    }
  }

  definition.strand_count = strands;
}

}  // namespace kodama::builder
