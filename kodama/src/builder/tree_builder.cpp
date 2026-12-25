#include "kodama/tree_builder.hpp"

#include "builder/analyzer/analyzer.hpp"
#include "builder/component_registry.hpp"
#include "builder/generator/generator.hpp"
#include "builder/ir/dump.hpp"
#include "builder/optimizer/optimizer.hpp"
#include "builder/parser/xml_parser.hpp"

namespace kodama {

namespace {

// 定義ファイルを読み、Generator に渡す IR にする
builder::ir::Tree make_ir(
  const builder::ComponentRegistry& registry,
  const bool enable_optimization,
  const std::vector<TreeSource>& sources,
  const std::string_view id,
  Blackboard& blackboard
) {
  std::vector<xml::Element> documents;
  documents.reserve(sources.size());
  for (const TreeSource& source : sources) documents.push_back(xml::parse(source.text, source.file));

  std::vector<const xml::Element*> document_pointers;
  for (const xml::Element& document : documents) document_pointers.push_back(&document);

  builder::ir::KeyTypeTable existing_keys;
  for (auto& [key, slot] : blackboard.slots()) existing_keys.emplace(key, slot->type);

  builder::ir::Tree tree = builder::Analyzer(registry, std::move(existing_keys), {}).analyze(document_pointers, id);
  if (enable_optimization) builder::Optimizer(registry, blackboard).optimize(tree);
  return tree;
}

}  // namespace

TreeBuilder::TreeBuilder() : registry_(std::make_unique<builder::ComponentRegistry>()) {
  builder::add_builtin_actions(*registry_);
}

TreeBuilder::~TreeBuilder() = default;
TreeBuilder::TreeBuilder(TreeBuilder&&) noexcept = default;
TreeBuilder& TreeBuilder::operator=(TreeBuilder&&) noexcept = default;

void TreeBuilder::add(const std::string& id, ComponentFactory factory, ComponentCategory category) const {
  registry_->add(id, std::move(factory), category);
}

std::unique_ptr<Tree> TreeBuilder::build(
  const std::vector<TreeSource>& sources,
  std::string_view id,
  std::shared_ptr<Blackboard> blackboard
) const {
  if (id.empty()) throw Error("build requires the id of the tree to run");
  if (!blackboard) blackboard = std::make_shared<Blackboard>();

  const builder::ir::Tree tree = make_ir(*registry_, enable_optimization_, sources, id, *blackboard);
  return builder::Generator(*registry_).generate(tree, std::move(blackboard));
}

std::string TreeBuilder::dump_ir(
  const std::vector<TreeSource>& sources,
  std::string_view id,
  std::shared_ptr<Blackboard> blackboard
) const {
  if (id.empty()) throw Error("dump_ir requires the id of the tree to dump");
  if (!blackboard) blackboard = std::make_shared<Blackboard>();

  return builder::ir::dump(make_ir(*registry_, enable_optimization_, sources, id, *blackboard));
}

}  // namespace kodama
