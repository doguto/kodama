#include "compiler/analyzer/source_file.hpp"

#include "kodama/core/status.hpp"

namespace kodama::analyzer {

using xml::Element;

void SourceFile::fail(Location location, const std::string& message) const { throw Error(where(location) + ": " + message); }

std::string SourceFile::where(Location location) const {
  return file_ + ":" + std::to_string(location.line) + ":" + std::to_string(location.column);
}

void SourceFile::allow_attributes(const Element& element, std::initializer_list<std::string_view> keys) const {
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    bool ok = attribute_name == "name";
    for (auto allowed : keys) ok |= attribute_name == allowed;
    if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
  }
}

const Element& SourceFile::tree(std::string_view id, const Element& at) const {
  for (auto& tree : root_.children) {
    if (tree.name == "Tree" && *tree.attribute("id") == id) return tree;
  }

  fail(at, "unknown tree '" + std::string(id) + "'");
}

size_t SourceFile::tree_count() const {
  size_t count = 0;
  for (auto& tree : root_.children) count += tree.name == "Tree";
  return count;
}

TreeParts SourceFile::parts(const Element& tree) const {
  const std::string& id = *tree.attribute("id");
  TreeParts out;

  for (auto& child : tree.children) {
    if (child.name == "Variable") {
      if (out.body) fail(child, "<Variable> must come before the node of <Tree id=\"" + id + "\">");
      out.variables.push_back(&child);
      continue;
    }

    if (out.body) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child node");
    out.body = &child;
  }

  if (!out.body) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child node");
  return out;
}

}  // namespace kodama::analyzer
