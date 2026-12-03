#include "kodama/tree/analysis.hpp"

#include <algorithm>

namespace kodama {

void analyze(TreeDefinition& definition) {
  const uint32_t node_count = (uint32_t)definition.size();

  // 根からリーフまでの最長チェーンが、どの strand の長さの上限にもなる
  std::vector<uint32_t> depth(node_count, 1);
  definition.max_depth = 0;
  for (uint32_t index = 0; index < node_count; index++) {
    for (uint32_t child = definition.first_child(index); child < definition.nodes[index].end; child = definition.next_sibling(child)) depth[child] = depth[index] + 1;
    definition.max_depth = std::max(definition.max_depth, depth[index]);
  }

  // Parallel の閾値と strand の配置: [0] メイン, Reactive* ごとに作業用1本,
  // Parallel の子ごとに1本
  definition.parallel_success_threshold.assign(node_count, 0);
  definition.parallel_failure_threshold.assign(node_count, 0);
  definition.reactive_scratch.assign(node_count, 0);
  definition.parallel_strands.assign(node_count, 0);
  uint32_t strands = 1;
  for (uint32_t index = 0; index < node_count; index++) {
    const Node& node = definition.nodes[index];
    if (is_reactive(node.kind)) definition.reactive_scratch[index] = strands++;
    if (node.kind == Kind::Decorator) definition.parallel_strands[index] = strands++;
    if (node.kind == Kind::ParallelAll) {
      const int total = (int)definition.child_count(index);
      definition.parallel_success_threshold[index] = total;  // 全部終わるまで待つ
      definition.parallel_failure_threshold[index] = node.parameter > 0 ? node.parameter : (node.parameter < 0 ? total + node.parameter + 1 : 1);
      definition.parallel_strands[index] = strands;
      strands += (uint32_t)total;
    }
    if (node.kind == Kind::Parallel) {
      const int total = (int)definition.child_count(index);
      // >0: 絶対値, <0: total + 値 + 1 (-1 == 全部), 0: 全部 (成功) / 1 (失敗)
      definition.parallel_success_threshold[index] = node.parameter > 0 ? node.parameter : (node.parameter < 0 ? total + node.parameter + 1 : total);
      definition.parallel_failure_threshold[index] = node.second_parameter > 0 ? node.second_parameter : (node.second_parameter < 0 ? total + node.second_parameter + 1 : 1);
      definition.parallel_strands[index] = strands;
      strands += (uint32_t)total;
    }
  }
  definition.strand_count = strands;
}

}  // namespace kodama
