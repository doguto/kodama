#include "compiler/analyzer/analyzer.hpp"

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/global_context.hpp"
#include "compiler/analyzer/tree_analyzer.hpp"

namespace kodama {

using xml::Element;

namespace {

// <Kodama> と <Tree> を検査し、<Tree> を id で引けるようにする
void register_document(const Element& document, analyzer::GlobalContext& context) {
  if (document.name != "Kodama") analyzer::fail(document, "root element must be <Kodama>");

  for (auto& [attribute_name, attribute_value] : document.attributes) {
    analyzer::fail(document, "<Kodama> has no attribute '" + attribute_name + "'");
  }

  for (auto& child : document.children) {
    if (child.name == "Variable") analyzer::fail(child, "<Variable> must be inside <Tree>");
    if (child.name != "Tree") analyzer::fail(child, "expected <Tree>, got <" + child.name + ">");

    const std::string* id = child.attribute("id");
    if (!id || id->empty()) analyzer::fail(child, "<Tree> requires 'id'");

    for (auto& [attribute_name, attribute_value] : child.attributes) {
      if (attribute_name != "id") analyzer::fail(child, "<Tree> has no attribute '" + attribute_name + "'");
    }

    auto [found, inserted] = context.definitions.emplace(*id, &child);
    if (!inserted) analyzer::fail(child, "duplicate tree '" + *id + "', already defined in " + to_string(found->second->location));
  }

  if (document.children.empty()) analyzer::fail(document, "no <Tree> defined");
}

}  // namespace

ir::Module Analyzer::analyze(const std::vector<const Element*>& documents, std::string_view entry) {
  analyzer::GlobalContext context(catalog_, options_.strict);
  for (auto* document : documents) register_document(*document, context);

  if (!entry.empty() && !context.definitions.count(entry)) {
    throw Error("unknown tree '" + std::string(entry) + "'");
  }

  ir::Module module;
  module.entry = std::string(entry);

  for (auto* document : documents) {
    for (auto& tree : document->children) {
      const std::string& id = *tree.attribute("id");
      module.trees.emplace(id, analyzer::TreeAnalyzer(context).analyze(tree, id == entry ? &existing_keys_ : nullptr));
    }
  }

  return module;
}

}  // namespace kodama
