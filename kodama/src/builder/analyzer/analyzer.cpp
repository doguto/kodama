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

ir::Tree Analyzer::analyze(const Element& document, const std::string_view entry_tree_id) { return analyze({&document}, entry_tree_id); }

ir::Tree Analyzer::analyze(const std::vector<const Element*>& documents, std::string_view entry_tree_id) {
  if (entry_tree_id.empty()) throw Error("the id of the entry tree is required");

  GlobalContext context(catalog_, options_.strict);
  analyze_trees(context, documents, entry_tree_id);

  const AnalyzedTree& analyzed = context.trees.find(entry_tree_id)->second;

  // 入口のツリーは根なので、根に求めるキー "@key" は "key" そのものになる
  NodeRemapper remapper([](const std::string& key) { return "{" + strip_root_mark(key) + "}"; }, nullptr, "");

  ir::Tree out;
  out.root = remapper.remap(*analyzed.root);
  out.variables = analyzed.variables;

  std::map<std::string, ir::Signature::Key, std::less<>> keys;
  for (auto& [key, entry] : analyzed.keys) {
    if (!is_root_key(key)) merge_key(keys, key, entry);
  }
  for (auto& [key, entry] : analyzed.keys) {
    if (is_root_key(key)) merge_key(keys, strip_root_mark(key), entry);
  }

  // 自身のキーと根に求めるキー、Blackboard にすでにあるキーの型を照らし合わせる
  for (auto& [key, root_entry] : analyzed.signature.root_keys) {
    auto own = analyzed.signature.keys.find(key);
    if (own == analyzed.signature.keys.end() || compatible(own->second, root_entry)) continue;

    fail(
        root_entry.location,
        "'@" + key + "' is " + describe(root_entry) + " here, but " + describe(own->second) + " in " + to_string(own->second.location));
  }

  for (auto& [key, key_entry] : keys) {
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

  for (auto& [key, key_entry] : keys) {
    if (!key_entry.type) continue;

    out.keys[key] = key_entry.type;

    script::Type type = script_type_of(*key_entry.type);
    if (type != script::Type::Unknown) out.environment[key] = {type, true};
  }

  return out;
}

void Analyzer::analyze_trees(GlobalContext& context, const std::vector<const Element*>& documents, std::string_view entry_tree_id) const {
  // <Kodama> 下の <Tree> 要素を GlobalContext に列挙し、 id で引けるようにする
  for (auto* document : documents) {
    if (document->name != "Kodama") fail(*document, "root element must be <Kodama>");

    for (const auto& attribute_name : document->attributes | std::views::keys) {
      fail(*document, "<Kodama> has no attribute '" + attribute_name + "'");
    }

    for (auto& child : document->children) {
      if (child.name == "Variable") fail(child, "<Variable> must be inside <Tree>");
      if (child.name != "Tree") fail(child, "expected <Tree>, got <" + child.name + ">");

      const std::string* id = child.get_attribute_value("id");
      if (!id || id->empty()) fail(child, "<Tree> requires 'id'");

      for (const auto& attribute_name : child.attributes | std::views::keys) {
        if (attribute_name != "id") fail(child, "<Tree> has no attribute '" + attribute_name + "'");
      }

      auto [found, inserted] = context.definitions.emplace(*id, &child);
      if (!inserted) fail(child, "duplicate tree '" + *id + "', already defined in " + to_string(found->second->location));
    }

    if (document->children.empty()) fail(*document, "no <Tree> defined");
  }

  if (!entry_tree_id.empty() && !context.definitions.contains(entry_tree_id)) {
    throw Error("unknown tree '" + std::string(entry_tree_id) + "'");
  }

  // 入口から呼ばれないツリーの誤りも出すため、すべて解析する
  for (auto* document : documents) {
    for (auto& tree : document->children) TreeAnalyzer(context).analyze(tree);
  }
}

}  // namespace kodama::builder
