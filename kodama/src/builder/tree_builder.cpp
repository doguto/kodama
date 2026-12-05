#include "kodama/tree_builder.hpp"

#include "builder/analyzer/analyzer.hpp"
#include "builder/generator/generator.hpp"
#include "builder/ir_dump.hpp"
#include "builder/optimizer/optimizer.hpp"
#include "node/builtin.hpp"
#include "xml/xml.hpp"

namespace kodama {

TreeBuilder::TreeBuilder() : catalog_(std::make_unique<NodeCatalog>()) { add_builtin_nodes(*catalog_); }

TreeBuilder::~TreeBuilder() = default;
TreeBuilder::TreeBuilder(TreeBuilder&&) noexcept = default;
TreeBuilder& TreeBuilder::operator=(TreeBuilder&&) noexcept = default;

void TreeBuilder::register_node(const std::string& id, std::function<std::unique_ptr<Leaf>()> make, bool decorator) const {
  catalog_->add(id, std::move(make), decorator);
}

namespace {

builder::ir::Tree make_ir(
  const NodeCatalog& catalog,
  bool enable_optimization,
  std::string_view text,
  std::string_view id,
  const Blackboard& blackboard,
  const std::string& file
) {
  if (id.empty()) throw Error(file + ": build requires the id of the tree to run");

  xml::Element root = xml::parse(text, file);

  builder::ir::KeyTypeTable existing_keys;
  for (auto& [key, slot] : blackboard.slots()) {
    existing_keys.emplace(key, slot->type);
  }

  builder::Analyzer analyzer(catalog, std::move(existing_keys), {});
  builder::ir::Tree tree = analyzer.analyze(root, id);

  if (enable_optimization) {
    builder::Optimizer(catalog, blackboard).optimize(tree);
  }
  return tree;
}

}  // namespace

std::unique_ptr<Tree> TreeBuilder::build(
  std::string_view text,
  std::string_view id,
  std::shared_ptr<Blackboard> blackboard,
  const std::string& file
) const {
  if (!blackboard) blackboard = std::make_shared<Blackboard>();

  builder::ir::Tree tree = make_ir(*catalog_, enable_optimization_, text, id, *blackboard, file);
  return builder::Generator(*catalog_).generate(tree, std::move(blackboard));
}

std::string TreeBuilder::dump_ir(
  std::string_view text,
  std::string_view id,
  std::shared_ptr<Blackboard> blackboard,
  const std::string& file
) const {
  if (!blackboard) blackboard = std::make_shared<Blackboard>();
  return builder::ir::dump(make_ir(*catalog_, enable_optimization_, text, id, *blackboard, file));
}

}  // namespace kodama
