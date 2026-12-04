#include "compiler/analyzer.hpp"

#include "compiler/analyzer/file_context.hpp"
#include "compiler/analyzer/source_file.hpp"
#include "compiler/analyzer/tree_analyzer.hpp"

namespace kodama {

using xml::Element;

namespace {

void validate_root(const analyzer::SourceFile& source) {
  const Element& root = source.root();
  if (root.name != "Kodama") source.fail(root, "root element must be <Kodama>");

  for (auto& [attribute_name, attribute_value] : root.attributes) {
    source.fail(root, "<Kodama> has no attribute '" + attribute_name + "'");
  }

  for (auto& child : root.children) {
    if (child.name == "Variable") source.fail(child, "<Variable> must be inside <Tree>");
    if (child.name != "Tree") source.fail(child, "expected <Tree>, got <" + child.name + ">");

    const std::string* id = child.attribute("id");
    if (!id || id->empty()) source.fail(child, "<Tree> requires 'id'");

    for (auto& [attribute_name, attribute_value] : child.attributes) {
      if (attribute_name != "id") source.fail(child, "<Tree> has no attribute '" + attribute_name + "'");
    }

    for (auto& other : root.children) {
      if (&other == &child) break;
      if (*other.attribute("id") == *id) source.fail(child, "duplicate tree '" + *id + "'");
    }
  }

  if (source.tree_count() == 0) source.fail(root, "no <Tree> defined");
}

}  // namespace

ir::Module Analyzer::analyze(const Element& root, const std::string& file, std::string_view entry) {
  analyzer::SourceFile source(root, file);
  validate_root(source);
  if (!entry.empty()) source.tree(entry, root);

  analyzer::FileContext context{source, catalog_, options_.strict, {}, {}, {}};

  ir::Module module;
  module.file = file;
  module.entry = std::string(entry);

  for (auto& tree : root.children) {
    const std::string& id = *tree.attribute("id");
    module.trees.emplace(id, analyzer::TreeAnalyzer(context).analyze(tree, id == entry ? &existing_keys_ : nullptr));
  }

  return module;
}

}  // namespace kodama
