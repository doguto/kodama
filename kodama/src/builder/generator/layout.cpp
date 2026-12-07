#include "builder/generator/layout.hpp"

#include <algorithm>

namespace kodama::builder {

void compute_layout(TreeDefinition& definition) {
  const uint32_t node_count = (uint32_t)definition.size();

  // 根から葉までの最長チェーンが、どの strand の長さの上限にもなる
  std::vector<uint32_t> depth(node_count, 1);
  definition.max_depth = 0;

  for (uint32_t index = 0; index < node_count; index++) {
    const uint32_t end = definition.nodes[index].end;
    for (uint32_t child = definition.first_child(index); child < end; child = definition.next_sibling(child)) {
      depth[child] = depth[index] + 1;
    }

    definition.max_depth = std::max(definition.max_depth, depth[index]);
  }
}

}  // namespace kodama::builder
