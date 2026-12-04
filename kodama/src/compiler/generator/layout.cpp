#include "compiler/generator/layout.hpp"

#include <algorithm>

namespace kodama {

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

  // >0: 絶対値, <0: total + 値 + 1 (-1 == 全部), 0: 既定値
  auto threshold = [](int parameter, int total, int default_value) {
    if (parameter > 0) return parameter;
    if (parameter < 0) return total + parameter + 1;
    return default_value;
  };

  uint32_t strands = 1;
  for (uint32_t index = 0; index < node_count; index++) {
    const Node& node = definition.nodes[index];

    if (is_reactive(node.kind)) definition.reactive_scratch[index] = strands++;
    if (node.kind == Kind::CustomDecorator) definition.parallel_strands[index] = strands++;

    if (node.kind == Kind::ParallelAll) {
      const int total = (int)definition.child_count(index);

      // 全部終わるまで待つ
      definition.parallel_success_threshold[index] = total;
      definition.parallel_failure_threshold[index] = threshold(node.parameter, total, 1);

      definition.parallel_strands[index] = strands;
      strands += (uint32_t)total;
    }

    if (node.kind == Kind::Parallel) {
      const int total = (int)definition.child_count(index);
      definition.parallel_success_threshold[index] = threshold(node.parameter, total, total);
      definition.parallel_failure_threshold[index] = threshold(node.second_parameter, total, 1);

      definition.parallel_strands[index] = strands;
      strands += (uint32_t)total;
    }
  }

  definition.strand_count = strands;
}

}  // namespace kodama
