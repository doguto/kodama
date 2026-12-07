#include "kodama/tree_builder.hpp"

#include "builder/analyzer/analyzer.hpp"
#include "builder/generator/generator.hpp"
#include "builder/ir_dump.hpp"
#include "builder/optimizer/optimizer.hpp"
#include "builder/catalog.hpp"
#include "builder/parser/xml.hpp"

namespace kodama {

TreeBuilder::TreeBuilder() : catalog_(std::make_unique<builder::NodeCatalog>()) {
  builder::add_builtin_actions(*catalog_);
}

TreeBuilder::~TreeBuilder() = default;
TreeBuilder::TreeBuilder(TreeBuilder&&) noexcept = default;
TreeBuilder& TreeBuilder::operator=(TreeBuilder&&) noexcept = default;

void TreeBuilder::add(const std::string& id, ComponentFactory factory, NodeCategory category) const {
  catalog_->add(id, std::move(factory), category);
}

std::unique_ptr<Tree> TreeBuilder::build(
  const std::vector<TreeSource>& sources,
  std::string_view id,
  std::shared_ptr<Blackboard> blackboard
) const {
  if (id.empty()) throw Error("build requires the id of the tree to run");
  if (!blackboard) blackboard = std::make_shared<Blackboard>();

  std::vector<xml::Element> documents;
  documents.reserve(sources.size());
  for (const TreeSource& source : sources) documents.push_back(xml::parse(source.text, source.file));

  std::vector<const xml::Element*> document_pointers;
  for (const xml::Element& document : documents) document_pointers.push_back(&document);

  builder::ir::KeyTypeTable existing_keys;
  for (auto& [key, slot] : blackboard->slots()) {
    existing_keys.emplace(key, slot->type);
  }

  builder::Analyzer analyzer(*catalog_, std::move(existing_keys), {});
  builder::ir::Tree tree = analyzer.analyze(document_pointers, id);

  if (enable_optimization_) {
    builder::Optimizer(*catalog_, *blackboard).optimize(tree);
  }

  return builder::Generator(*catalog_).generate(tree, std::move(blackboard));
}

std::string TreeBuilder::dump_ir(
  const std::vector<TreeSource>& sources,
  std::string_view id,
  std::shared_ptr<Blackboard> blackboard
) const {
  if (id.empty()) throw Error("dump_ir requires the id of the tree to dump");
  if (!blackboard) blackboard = std::make_shared<Blackboard>();

  std::vector<xml::Element> documents;
  documents.reserve(sources.size());
  for (const TreeSource& source : sources) documents.push_back(xml::parse(source.text, source.file));

  std::vector<const xml::Element*> document_pointers;
  for (const xml::Element& document : documents) document_pointers.push_back(&document);

  builder::ir::KeyTypeTable existing_keys;
  for (auto& [key, slot] : blackboard->slots()) {
    existing_keys.emplace(key, slot->type);
  }

  builder::Analyzer analyzer(*catalog_, std::move(existing_keys), {});
  builder::ir::Tree tree = analyzer.analyze(document_pointers, id);

  if (enable_optimization_) {
    builder::Optimizer(*catalog_, *blackboard).optimize(tree);
  }

  return builder::ir::dump(tree);
}

}  // namespace kodama
