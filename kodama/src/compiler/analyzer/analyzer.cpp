#include "compiler/analyzer/analyzer.hpp"

#include <map>

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/global_context.hpp"
#include "compiler/analyzer/key_type.hpp"
#include "compiler/analyzer/node_copier.hpp"
#include "compiler/analyzer/tree_analyzer.hpp"
#include "compiler/type_name.hpp"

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

    const std::string* id = child.get_attribute_value("id");
    if (!id || id->empty()) analyzer::fail(child, "<Tree> requires 'id'");

    for (auto& [attribute_name, attribute_value] : child.attributes) {
      if (attribute_name != "id") analyzer::fail(child, "<Tree> has no attribute '" + attribute_name + "'");
    }

    auto [found, inserted] = context.definitions.emplace(*id, &child);
    if (!inserted) analyzer::fail(child, "duplicate tree '" + *id + "', already defined in " + to_string(found->second->location));
  }

  if (document.children.empty()) analyzer::fail(document, "no <Tree> defined");
}

using KeyTable = std::map<std::string, ir::Signature::Key, std::less<>>;

bool is_root_key(const std::string& key) { return !key.empty() && key[0] == '@'; }

std::string without_at(const std::string& key) { return is_root_key(key) ? key.substr(1) : key; }

// 入口のツリーのキーと根に求めるキー、Blackboard にすでにあるキーの型を照らし合わせる
void check_entry(const ir::Signature& signature, KeyTable& keys, const ir::KeyTypeTable& existing_keys) {
  for (auto& [key, entry] : signature.root_keys) {
    auto own = signature.keys.find(key);
    if (own == signature.keys.end() || analyzer::compatible(own->second, entry)) continue;

    analyzer::fail(
        entry.location,
        "'@" + key + "' is " + analyzer::describe(entry) + " here, but " + analyzer::describe(own->second) + " in " + to_string(own->second.location));
  }

  for (auto& [key, entry] : keys) {
    auto existing = existing_keys.find(key);
    if (existing == existing_keys.end() || !entry.type) continue;

    ir::Signature::Key slot{existing->second, true, false, {}};
    if (!analyzer::compatible(entry, slot)) {
      analyzer::fail(
          entry.location, "'" + key + "' is " + analyzer::describe(entry) + " here, but " + type_name(*existing->second) + " in the blackboard");
    }

    // スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
    entry.type = existing->second;
    entry.exact = true;
  }
}

// 解析済みのツリーを入口として取り出す。根に求めるキーは、そのまま根のキーになる
ir::Tree module_tree(const analyzer::AnalyzedTree& analyzed, const ir::KeyTypeTable* existing_keys) {
  analyzer::NodeCopier copier([](const std::string& key) { return "{" + without_at(key) + "}"; }, nullptr, "");

  ir::Tree out;
  out.root = copier.copy(*analyzed.root);
  out.signature = analyzed.signature;
  out.variables = analyzed.variables;

  KeyTable keys;
  for (auto& [key, entry] : analyzed.keys) {
    if (!is_root_key(key)) analyzer::merge_key(keys, key, entry);
  }
  for (auto& [key, entry] : analyzed.keys) {
    if (is_root_key(key)) analyzer::merge_key(keys, without_at(key), entry);
  }

  if (existing_keys) check_entry(analyzed.signature, keys, *existing_keys);

  for (auto& [key, entry] : keys) {
    if (!entry.type) continue;

    out.keys[key] = entry.type;

    script::Type type = analyzer::script_type_of(*entry.type);
    if (type != script::Type::Unknown) out.environment[key] = {type, true};
  }

  return out;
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
      const std::string& id = *tree.get_attribute_value("id");
      const analyzer::AnalyzedTree& analyzed = analyzer::TreeAnalyzer(context).analyze(tree);
      module.trees.emplace(id, module_tree(analyzed, id == entry ? &existing_keys_ : nullptr));
    }
  }

  return module;
}

}  // namespace kodama
