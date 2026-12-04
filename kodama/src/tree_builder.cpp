#include "kodama/tree_builder.hpp"

#include <fstream>
#include <sstream>

#include "compiler/analyzer/analyzer.hpp"
#include "compiler/generator/generator.hpp"
#include "compiler/optimizer/optimizer.hpp"
#include "compiler/optimizer/rules/rules.hpp"
#include "compiler/optimizer/slot_layout.hpp"
#include "compiler/optimizer/tree_rewriter.hpp"
#include "node/builtin.hpp"
#include "xml/xml.hpp"

namespace kodama {

TreeBuilder::TreeBuilder() : catalog_(std::make_unique<NodeCatalog>()) { add_builtin_nodes(*catalog_); }

TreeBuilder::~TreeBuilder() = default;
TreeBuilder::TreeBuilder(TreeBuilder&&) noexcept = default;
TreeBuilder& TreeBuilder::operator=(TreeBuilder&&) noexcept = default;

void TreeBuilder::register_node(const std::string& id, std::function<std::unique_ptr<Leaf>()> make, bool decorator) {
  catalog_->add(id, std::move(make), decorator);
}

std::unique_ptr<Tree> TreeBuilder::build(const std::string& path, std::string_view id, std::shared_ptr<Blackboard> blackboard) const {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw Error(path + ": cannot open");

  std::stringstream stream;
  stream << in.rdbuf();
  return build_from_text(stream.str(), id, std::move(blackboard), path);
}

std::unique_ptr<Tree> TreeBuilder::build_from_text(
  std::string_view text,
  std::string_view id,
  std::shared_ptr<Blackboard> blackboard,
  const std::string& file
) const {
  if (id.empty()) throw Error(file + ": build requires the id of the tree to run");
  if (!blackboard) blackboard = std::make_shared<Blackboard>();

  xml::Element root = xml::parse(text, file);

  ir::KeyTypeTable existing_keys;
  for (auto& [key, slot] : blackboard->slots()) {
    existing_keys.emplace(key, slot->type);
  }

  Analyzer analyzer(*catalog_, std::move(existing_keys), {});
  ir::Module module = analyzer.analyze(root, id);

  if (optimization_) {
    Optimizer optimizer;
    optimizer.add(std::make_unique<TreeRewriter>(rules::standard_rules(*catalog_)));
    optimizer.add(std::make_unique<SlotLayout>(*blackboard));
    optimizer.run(module);
  }

  return Generator(*catalog_).generate(module, std::move(blackboard));
}

}  // namespace kodama
