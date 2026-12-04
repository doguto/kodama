#include "compiler/analyzer/tree_parts.hpp"

#include <string>

#include "compiler/analyzer/diagnostics.hpp"

namespace kodama::analyzer {

TreeParts tree_parts(const xml::Element& tree) {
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
