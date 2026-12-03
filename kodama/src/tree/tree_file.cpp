#include "kodama/tree/tree_file.hpp"

#include <fstream>
#include <sstream>

#include "kodama/core/status.hpp"
#include "kodama/tree/loader.hpp"
#include "kodama/xml/xml.hpp"

namespace kodama {

using xml::Element;

TreeFile TreeFile::parse(std::string_view text, const std::string& filename) {
  Element root = xml::parse(text, filename);
  Loader loader(root, filename);
  if (root.name != "Kodama") loader.fail(root, "root element must be <Kodama>");

  for (auto& tree : root.children) {
    if (tree.name == "Variable") {
      loader.add_variable(tree);
      continue;
    }

    if (tree.name != "Tree") loader.fail(tree, "expected <Tree> or <Variable>, got <" + tree.name + ">");

    const std::string* id = tree.attribute("id");
    if (!id || id->empty()) loader.fail(tree, "<Tree> requires 'id'");

    for (auto& [attribute_name, attribute_value] : tree.attributes)
      if (attribute_name != "id") loader.fail(tree, "<Tree> has no attribute '" + attribute_name + "'");

    for (auto& other : root.children) {
      if (&other == &tree) break;
      if (other.name == "Tree" && *other.attribute("id") == *id) loader.fail(tree, "duplicate tree '" + *id + "'");
    }
  }

  if (loader.tree_count() == 0) loader.fail(root, "no <Tree> defined");

  TreeFile file;
  for (auto& [attribute_name, attribute_value] : root.attributes) {
    if (attribute_name == "main") file.main_ = attribute_value;
    else loader.fail(root, "<Kodama> has no attribute '" + attribute_name + "'");
  }

  if (file.main_.empty()) {
    if (loader.tree_count() > 1) loader.fail(root, "<Kodama> requires 'main' when it has several trees");

    for (auto& tree : root.children)
      if (tree.name == "Tree") file.main_ = *tree.attribute("id");
  }

  // main が存在しない id ならここでエラーにする
  loader.tree(file.main_, root);

  for (auto& tree : root.children)
    if (tree.name == "Tree") file.trees_.emplace(*tree.attribute("id"), loader.build(tree));

  return file;
}

TreeFile TreeFile::load(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw Error(path + ": cannot open");

  std::stringstream stream;
  stream << in.rdbuf();
  return parse(stream.str(), path);
}

std::shared_ptr<const TreeDefinition> TreeFile::get(std::string_view id) const {
  auto found = trees_.find(id);
  if (found == trees_.end()) throw Error("unknown tree '" + std::string(id) + "'");
  return found->second;
}

std::vector<std::string> TreeFile::ids() const {
  std::vector<std::string> out;
  for (auto& [id, tree] : trees_) out.push_back(id);
  return out;
}

}  // namespace kodama
