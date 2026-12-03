#include "kodama/tree/builder.hpp"

#include <utility>

#include "kodama/tree/analysis.hpp"

namespace kodama {

uint32_t TreeBuilder::begin(Kind kind, int32_t parameter, int32_t second_parameter, std::string name) {
  if (kind == Kind::Leaf) throw Error("use leaf() for leaves");

  const uint32_t index = (uint32_t)definition_.nodes.size();
  definition_.nodes.push_back(Node{ kind, 0, 0, parameter, second_parameter });
  definition_.names.push_back(name.empty() ? kind_name(kind) : std::move(name));
  open_.push_back(index);

  return index;
}

void TreeBuilder::end() {
  if (open_.empty()) throw Error("end() without begin()");

  const uint32_t index = open_.back();
  open_.pop_back();
  definition_.nodes[index].end = (uint32_t)definition_.nodes.size();
  validate(index);
}

uint32_t TreeBuilder::leaf(std::string type, Attributes attributes, std::string name) {
  const uint32_t index = (uint32_t)definition_.nodes.size();
  definition_.nodes.push_back(Node{ Kind::Leaf, index + 1, (uint32_t)definition_.leaves.size(), 0, 0 });
  definition_.names.push_back(name.empty() ? type : std::move(name));
  definition_.leaves.push_back(LeafSpecification{ std::move(type), std::move(attributes), nullptr });
  return index;
}

uint32_t TreeBuilder::leaf(LeafSpecification specification, std::string name) {
  const uint32_t index = (uint32_t)definition_.nodes.size();
  definition_.nodes.push_back(Node{ Kind::Leaf, index + 1, (uint32_t)definition_.leaves.size(), 0, 0 });
  definition_.names.push_back(name.empty() ? specification.type : std::move(name));
  definition_.leaves.push_back(std::move(specification));
  return index;
}

uint32_t TreeBuilder::begin_precondition(LeafSpecification condition, Status otherwise, std::string name) {
  if (otherwise != Status::Success && otherwise != Status::Failure)
    throw Error("Precondition: otherwise must be Success or Failure");

  const uint32_t index = begin(Kind::Precondition, 0, static_cast<int32_t>(otherwise), std::move(name));
  definition_.nodes[index].leaf = (uint32_t)definition_.leaves.size();
  definition_.leaves.push_back(std::move(condition));
  return index;
}

uint32_t TreeBuilder::begin_with_leaves(
    Kind kind,
    std::vector<LeafSpecification> specifications,
    int32_t parameter,
    int32_t second_parameter,
    std::string name) {
  const uint32_t index = begin(kind, parameter, second_parameter, std::move(name));
  definition_.nodes[index].leaf = (uint32_t)definition_.leaves.size();
  for (auto& specification : specifications) definition_.leaves.push_back(std::move(specification));
  return index;
}

std::shared_ptr<const TreeDefinition> TreeBuilder::build() {
  if (!open_.empty()) throw Error("unbalanced begin/end: '" + definition_.names[open_.back()] + "' is not closed");
  if (definition_.nodes.empty()) throw Error("empty tree");
  if (definition_.nodes[0].end != definition_.nodes.size()) throw Error("a tree has exactly one root");

  analyze(definition_);
  auto out = std::make_shared<const TreeDefinition>(std::move(definition_));
  definition_ = TreeDefinition{};
  return out;
}

void TreeBuilder::validate(uint32_t index) const {
  const Node& node = definition_.nodes[index];
  const uint32_t children = definition_.child_count(index);

  if (is_decorator(node.kind) && children != 1) throw Error(definition_.names[index] + ": decorator needs exactly 1 child");
  if (!is_decorator(node.kind) && children < 1) throw Error(definition_.names[index] + ": control node needs children");
  if (node.kind == Kind::Switch && children != (uint32_t)node.parameter + 1)
    throw Error(definition_.names[index] + ": Switch needs one child per case plus a default");
}

}  // namespace kodama
