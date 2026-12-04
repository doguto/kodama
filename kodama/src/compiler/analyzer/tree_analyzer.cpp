#include "compiler/analyzer/tree_analyzer.hpp"

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/key_type.hpp"
#include "compiler/analyzer/node_analyzer.hpp"
#include "compiler/analyzer/node_copier.hpp"
#include "compiler/analyzer/signature_builder.hpp"
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/analyzer/tree_parts.hpp"
#include "compiler/analyzer/variable_analyzer.hpp"
#include "compiler/type_name.hpp"

namespace kodama::analyzer {

using xml::Element;

namespace {

bool is_root_key(const std::string& key) { return !key.empty() && key[0] == '@'; }

std::string without_at(const std::string& key) { return is_root_key(key) ? key.substr(1) : key; }

}  // namespace

ir::Tree TreeAnalyzer::analyze(const Element& tree, const ir::KeyTypeTable* existing_keys) {
  const AnalyzedTree& analyzed = analyze_tree(tree);

  // 入口では、根に求めるキーは自分のキーそのもの
  NodeCopier copier([](const std::string& key) { return "{" + without_at(key) + "}"; }, nullptr, "");

  ir::Tree out;
  out.root = copier.copy(*analyzed.root);
  out.signature = analyzed.signature;
  out.variables = analyzed.variables;

  KeyTable keys;
  for (auto& [key, entry] : analyzed.keys) {
    if (!is_root_key(key)) merge_key(keys, key, entry);
  }
  for (auto& [key, entry] : analyzed.keys) {
    if (is_root_key(key)) merge_key(keys, without_at(key), entry);
  }

  if (existing_keys) check_entry(analyzed.signature, keys, *existing_keys);

  for (auto& [key, entry] : keys) {
    if (!entry.type) continue;

    out.keys[key] = entry.type;

    script::Type type = script_type_of(*entry.type);
    if (type != script::Type::Unknown) out.environment[key] = {type, true};
  }

  return out;
}

const AnalyzedTree& TreeAnalyzer::analyze_tree(const Element& tree) {
  const std::string& id = *tree.attribute("id");
  if (auto found = context_.trees.find(id); found != context_.trees.end()) return found->second;

  context_.call_stack.push_back(id);

  TreeContext tree_context(context_);
  TreeParts parts = tree_parts(tree);
  for (auto* element : parts.variables) VariableAnalyzer(tree_context).analyze(*element);

  AnalyzedTree out;
  out.root = NodeAnalyzer(tree_context).analyze(*parts.body);
  out.signature = SignatureBuilder(tree_context).build();

  // 自分のキーを先に入れ、埋め込んだ呼び出し先のキーで型を補う
  for (auto& [key, entry] : out.signature.keys) merge_key(out.keys, key, entry);
  for (auto& [key, entry] : out.signature.root_keys) merge_key(out.keys, "@" + key, entry);
  for (auto& [key, entry] : tree_context.inlined_keys) merge_key(out.keys, key, entry);

  out.variables = std::move(tree_context.variables);
  for (auto& variable : tree_context.inlined_variables) out.variables.push_back(std::move(variable));

  context_.call_stack.pop_back();
  return context_.trees.emplace(id, std::move(out)).first->second;
}

void TreeAnalyzer::check_entry(const ir::Signature& signature, KeyTable& keys, const ir::KeyTypeTable& existing_keys) {
  for (auto& [key, entry] : signature.root_keys) {
    auto own = signature.keys.find(key);
    if (own == signature.keys.end() || compatible(own->second, entry)) continue;

    fail(entry.location, "'@" + key + "' is " + describe(entry) + " here, but " + describe(own->second) + " in " + to_string(own->second.location));
  }

  for (auto& [key, entry] : keys) {
    auto existing = existing_keys.find(key);
    if (existing == existing_keys.end() || !entry.type) continue;

    ir::Signature::Key slot{existing->second, true, false, {}};
    if (!compatible(entry, slot)) {
      fail(entry.location, "'" + key + "' is " + describe(entry) + " here, but " + type_name(*existing->second) + " in the blackboard");
    }

    // スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
    entry.type = existing->second;
    entry.exact = true;
  }
}

}  // namespace kodama::analyzer
