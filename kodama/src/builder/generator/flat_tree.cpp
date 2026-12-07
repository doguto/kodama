#include "builder/generator/flat_tree.hpp"

#include <algorithm>

namespace kodama::builder {

namespace {

class Flattener final : public ir::Visitor {
 public:
  FlatTree tree;

  void visit(ir::Action& node) override { end(begin(node, Kind::Action)); }
  void visit(ir::Script& node) override { end(begin(node, Kind::Script)); }
  void visit(ir::Constant& node) override { end(begin(node, Kind::Constant)); }

  void visit(ir::Decorator& node) override {
    const uint32_t index = begin(node, node.kind);
    node.child->accept(*this);
    end(index);
  }

  void visit(ir::Control& node) override {
    const uint32_t index = begin(node, node.kind);
    for (auto& child : node.children) child->accept(*this);
    end(index);
  }

 private:
  uint32_t begin(const ir::Node& node, Kind kind) {
    const uint32_t index = (uint32_t)tree.nodes.size();
    tree.nodes.push_back(FlatNode{kind, 0, &node});
    depth_++;
    tree.max_depth = std::max(tree.max_depth, depth_);
    return index;
  }

  void end(uint32_t index) {
    tree.nodes[index].end = (uint32_t)tree.nodes.size();
    depth_--;
  }

  uint32_t depth_ = 0;
};

}  // namespace

uint32_t FlatTree::first_child(const uint32_t index) const { return index + 1; }

uint32_t FlatTree::child_count(const uint32_t index) const {
  uint32_t count = 0;
  for (uint32_t child = first_child(index); child < nodes[index].end; child = next_sibling(child)) count++;
  return count;
}

FlatTree flatten(ir::Node& root) {
  Flattener flattener;
  root.accept(flattener);
  return std::move(flattener.tree);
}

}  // namespace kodama::builder
