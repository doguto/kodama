#include "builder/generator/tree_size.hpp"

#include <algorithm>

#include "builder/ir/multiple_children_node.hpp"
#include "builder/ir/single_child_node.hpp"

namespace kodama::builder {

namespace {

void add(const ir::Node& node, const uint32_t depth, TreeSize& size) {
  size.node_count++;
  size.max_depth = std::max(size.max_depth, depth);

  if (auto* parent = dynamic_cast<const ir::SingleChildNode*>(&node)) add(*parent->child, depth + 1, size);
  if (auto* parent = dynamic_cast<const ir::MultipleChildrenNode*>(&node)) {
    for (auto& child : parent->children) add(*child, depth + 1, size);
  }
}

}  // namespace

TreeSize measure(const ir::Node& root) {
  TreeSize size;
  add(root, 1, size);
  return size;
}

}  // namespace kodama::builder
