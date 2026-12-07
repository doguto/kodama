#include "builder/analyzer/analyzer.hpp"

#include <map>
#include <ranges>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/global_context.hpp"
#include "builder/analyzer/key_type.hpp"
#include "builder/analyzer/node_remapper.hpp"
#include "builder/analyzer/tree_analyzer.hpp"
#include "builder/helper/key_notation_helper.hpp"
#include "builder/type_name.hpp"

namespace kodama::builder {

using xml::Element;

void Analyzer::check(const std::vector<const Element*>& documents) {
  GlobalContext context(catalog_, options_.strict);
  analyze_trees(context, documents, {});
}

void Analyzer::check(const Element& document) { check({&document}); }

ir::Tree Analyzer::analyze(const Element& document, const std::string_view entry_tree_id) {
  return analyze({&document}, entry_tree_id);
}

ir::Tree Analyzer::analyze(const std::vector<const Element*>& documents, std::string_view entry_tree_id) {
  if (entry_tree_id.empty()) throw Error("the id of the entry tree is required");

  GlobalContext context(catalog_, options_.strict);
  analyze_trees(context, documents, entry_tree_id);

  const AnalyzedTree& analyzed = context.trees.find(entry_tree_id)->second;

  // 入口のツリーは根なので、根に求めるキー "@key" を "key" そのものに変更する
  NodeRemapper remapper([](const std::string& key) { return "{" + strip_root_mark(key) + "}"; }, nullptr, "");

  ir::Tree ir_tree;
  ir_tree.root = remapper.remap(*analyzed.root);
  ir_tree.variables = analyzed.variables;

  std::map<std::string, ir::Signature::Key, std::less<>> signature_map;
  for (auto& [key, entry] : analyzed.keys) {
    if (!is_root_key(key)) merge_key(signature_map, key, entry);
  }
  for (auto& [key, entry] : analyzed.keys) {
    if (is_root_key(key)) merge_key(signature_map, strip_root_mark(key), entry);
  }

  // 自身のキーと根に求めるキー、Blackboard にすでにあるキーの型を照らし合わせる
  for (auto& [key, root_entry] : analyzed.signature.root_keys) {
    auto own = analyzed.signature.keys.find(key);
    if (own == analyzed.signature.keys.end() || compatible(own->second, root_entry)) continue;

    fail(
        root_entry.location,
        "'@" + key + "' is " + describe(root_entry) + " here, but " + describe(own->second) + " in " + to_string(own->second.location));
  }

  for (auto& [key, key_entry] : signature_map) {
    auto existing = existing_keys_.find(key);
    if (existing == existing_keys_.end() || !key_entry.type) continue;

    ir::Signature::Key slot{existing->second, true, false, {}};
    if (!compatible(key_entry, slot)) {
      fail(key_entry.location, "'" + key + "' is " + describe(key_entry) + " here, but " + type_name(*existing->second) + " in the blackboard");
    }

    // スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
    key_entry.type = existing->second;
    key_entry.exact = true;
  }

  for (auto& [key, key_entry] : signature_map) {
    if (!key_entry.type) continue;

    ir_tree.keys[key] = key_entry.type;

    script::Type type = script_type_of(*key_entry.type);
    if (type != script::Type::Unknown) ir_tree.environment[key] = {type, true};
  }

  return ir_tree;
}

void Analyzer::analyze_trees(GlobalContext& context, const std::vector<const Element*>& elements, std::string_view entry_tree_id) const {
  // <Kodama> 下の <Tree> 要素を GlobalContext に列挙し、 id で引けるようにする
  for (auto* element : elements) {
    if (element->name != "Kodama") fail(*element, "root element must be <Kodama>");

    for (const auto& attribute_name : element->attributes | std::views::keys) {
      fail(*element, "<Kodama> has no attribute '" + attribute_name + "'");
    }

    for (auto& tree_element : element->children) {
      if (tree_element.name == "Variable") fail(tree_element, "<Variable> must be inside <Tree>");
      if (tree_element.name != "Tree") fail(tree_element, "expected <Tree>, got <" + tree_element.name + ">");

      const std::string* id = tree_element.get_attribute_value("id");
      if (!id || id->empty()) fail(tree_element, "<Tree> requires 'id'");

      for (const auto& attribute_name : tree_element.attributes | std::views::keys) {
        if (attribute_name != "id") fail(tree_element, "<Tree> has no attribute '" + attribute_name + "'");
      }

      auto [found, inserted] = context.definitions.emplace(*id, &tree_element);
      if (!inserted) fail(tree_element, "duplicate tree '" + *id + "', already defined in " + to_string(found->second->location));
    }

    if (element->children.empty()) fail(*element, "no <Tree> defined");
  }

  if (!entry_tree_id.empty() && !context.definitions.contains(entry_tree_id)) {
    throw Error("unknown tree '" + std::string(entry_tree_id) + "'");
  }

  // 入口から呼ばれないツリーの誤りも出すため、すべて解析する
  for (auto* element : elements) {
    for (auto& tree_element : element->children) {
      TreeAnalyzer(context).analyze(tree_element);
    }
  }
}

}  // namespace kodama::builder
