#include "builder/analyzer/analyzer.hpp"

#include <map>
#include <ranges>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/global_context.hpp"
#include "builder/analyzer/key_type.hpp"
#include "builder/analyzer/node_copier.hpp"
#include "builder/analyzer/tree_analyzer.hpp"
#include "builder/helper/key_notation_helper.hpp"
#include "builder/type_name.hpp"

namespace kodama::builder {

using xml::Element;

ir::Module Analyzer::analyze(const std::vector<const Element*>& xml_elements, std::string_view entry_tree_id) {
  GlobalContext context(catalog_, options_.strict);

  // <Kodama> 下の <Tree> 要素を GlocalContext に列挙し、 id で引けるようにする
  for (auto* root_element : xml_elements) {
    if (root_element->name != "Kodama") fail(*root_element, "root element must be <Kodama>");

    for (const auto &attribute_name: root_element->attributes | std::views::keys) {
      fail(*root_element, "<Kodama> has no attribute '" + attribute_name + "'");
    }

    for (auto& child : root_element->children) {
      if (child.name == "Variable") fail(child, "<Variable> must be inside <Tree>");
      if (child.name != "Tree") fail(child, "expected <Tree>, got <" + child.name + ">");

      const std::string* id = child.get_attribute_value("id");
      if (!id || id->empty()) fail(child, "<Tree> requires 'id'");

      for (const auto &attribute_name: child.attributes | std::views::keys) {
        if (attribute_name != "id") fail(child, "<Tree> has no attribute '" + attribute_name + "'");
      }

      auto [found, inserted] = context.definitions.emplace(*id, &child);
      if (!inserted) fail(child, "duplicate tree '" + *id + "', already defined in " + to_string(found->second->location));
    }

    if (root_element->children.empty()) fail(*root_element, "no <Tree> defined");
  }

  if (!entry_tree_id.empty() && !context.definitions.contains(entry_tree_id)) {
    throw Error("unknown tree '" + std::string(entry_tree_id) + "'");
  }

  ir::Module module;
  module.entry = std::string(entry_tree_id);

  for (auto* root_element : xml_elements) {
    for (auto& tree : root_element->children) {
      const std::string& id = *tree.get_attribute_value("id");
      const AnalyzedTree& analyzed = TreeAnalyzer(context).analyze(tree);

      // 解析済みのツリーを入口として取り出す。入口のツリーは根なので、根に求めるキー "@key" は "key" そのものになる
      NodeCopier copier([](const std::string& key) { return "{" + strip_root_mark(key) + "}"; }, nullptr, "");

      ir::Tree out;
      out.root = copier.copy(*analyzed.root);
      out.signature = analyzed.signature;
      out.variables = analyzed.variables;

      std::map<std::string, ir::Signature::Key, std::less<>> keys;
      for (auto& [key, entry] : analyzed.keys) {
        if (!is_root_key(key)) merge_key(keys, key, entry);
      }
      for (auto& [key, entry] : analyzed.keys) {
        if (is_root_key(key)) merge_key(keys, strip_root_mark(key), entry);
      }

      // 入口のツリーでは、自身のキーと根に求めるキー、Blackboard にすでにあるキーの型を照らし合わせる
      if (id == entry_tree_id) {
        for (auto& [key, root_entry] : analyzed.signature.root_keys) {
          auto own = analyzed.signature.keys.find(key);
          if (own == analyzed.signature.keys.end() || compatible(own->second, root_entry)) continue;

          fail(
              root_entry.location,
              "'@" + key + "' is " + describe(root_entry) + " here, but " + describe(own->second) + " in " +
                  to_string(own->second.location));
        }

        for (auto& [key, key_entry] : keys) {
          auto existing = existing_keys_.find(key);
          if (existing == existing_keys_.end() || !key_entry.type) continue;

          ir::Signature::Key slot{existing->second, true, false, {}};
          if (!compatible(key_entry, slot)) {
            fail(
                key_entry.location,
                "'" + key + "' is " + describe(key_entry) + " here, but " + type_name(*existing->second) + " in the blackboard");
          }

          // スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
          key_entry.type = existing->second;
          key_entry.exact = true;
        }
      }

      for (auto& [key, key_entry] : keys) {
        if (!key_entry.type) continue;

        out.keys[key] = key_entry.type;

        script::Type type = script_type_of(*key_entry.type);
        if (type != script::Type::Unknown) out.environment[key] = {type, true};
      }

      module.trees.emplace(id, std::move(out));
    }
  }

  return module;
}

}  // namespace kodama::builder
