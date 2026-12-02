#include "kodama/tree/builder.hpp"

#include <utility>

#include "kodama/tree/analysis.hpp"

namespace kodama {

uint32_t TreeBuilder::begin(Kind k, int32_t param, int32_t param2, std::string name) {
  if (k == Kind::Leaf) throw Error("use leaf() for leaves");
  const uint32_t i = (uint32_t)def_.nodes.size();
  def_.nodes.push_back(Node{ k, 0, 0, param, param2 });
  def_.names.push_back(name.empty() ? kind_name(k) : std::move(name));
  open_.push_back(i);
  return i;
}

void TreeBuilder::end() {
  if (open_.empty()) throw Error("end() without begin()");
  const uint32_t i = open_.back();
  open_.pop_back();
  def_.nodes[i].end = (uint32_t)def_.nodes.size();
  validate(i);
}

uint32_t TreeBuilder::leaf(std::string type, Attrs attrs, std::string name) {
  const uint32_t i = (uint32_t)def_.nodes.size();
  def_.nodes.push_back(Node{ Kind::Leaf, i + 1, (uint32_t)def_.leaves.size(), 0, 0 });
  def_.names.push_back(name.empty() ? type : std::move(name));
  def_.leaves.push_back(LeafSpec{ std::move(type), std::move(attrs), nullptr });
  return i;
}

uint32_t TreeBuilder::leaf(LeafSpec spec, std::string name) {
  const uint32_t i = (uint32_t)def_.nodes.size();
  def_.nodes.push_back(Node{ Kind::Leaf, i + 1, (uint32_t)def_.leaves.size(), 0, 0 });
  def_.names.push_back(name.empty() ? spec.type : std::move(name));
  def_.leaves.push_back(std::move(spec));
  return i;
}

uint32_t TreeBuilder::begin_precondition(LeafSpec cond, Status otherwise, std::string name) {
  if (otherwise != Status::Success && otherwise != Status::Failure)
    throw Error("Precondition: otherwise must be Success or Failure");
  const uint32_t i = begin(Kind::Precondition, 0, static_cast<int32_t>(otherwise), std::move(name));
  def_.nodes[i].leaf = (uint32_t)def_.leaves.size();
  def_.leaves.push_back(std::move(cond));
  return i;
}

uint32_t TreeBuilder::begin_with_leaves(Kind k, std::vector<LeafSpec> specs, int32_t param, int32_t param2, std::string name) {
  const uint32_t i = begin(k, param, param2, std::move(name));
  def_.nodes[i].leaf = (uint32_t)def_.leaves.size();
  for (auto& s : specs) def_.leaves.push_back(std::move(s));
  return i;
}

std::shared_ptr<const TreeDef> TreeBuilder::build() {
  if (!open_.empty()) throw Error("unbalanced begin/end: '" + def_.names[open_.back()] + "' is not closed");
  if (def_.nodes.empty()) throw Error("empty tree");
  if (def_.nodes[0].end != def_.nodes.size()) throw Error("a tree has exactly one root");
  analyze(def_);
  auto out = std::make_shared<const TreeDef>(std::move(def_));
  def_ = TreeDef{};
  return out;
}

void TreeBuilder::validate(uint32_t i) const {
  const Node& n = def_.nodes[i];
  const uint32_t children = def_.child_count(i);
  if (is_decorator(n.kind) && children != 1) throw Error(def_.names[i] + ": decorator needs exactly 1 child");
  if (!is_decorator(n.kind) && children < 1) throw Error(def_.names[i] + ": control node needs children");
  if (n.kind == Kind::Switch && children != (uint32_t)n.param + 1)
    throw Error(def_.names[i] + ": Switch needs one child per case plus a default");
}

}  // namespace kodama
