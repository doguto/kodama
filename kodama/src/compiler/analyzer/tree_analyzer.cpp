#include "compiler/analyzer/tree_analyzer.hpp"

#include <algorithm>
#include <vector>

#include "compiler/analyzer/key_type.hpp"
#include "compiler/analyzer/node_analyzer.hpp"
#include "compiler/analyzer/signature_builder.hpp"
#include "compiler/analyzer/tree_context.hpp"
#include "compiler/analyzer/variable_analyzer.hpp"
#include "compiler/type_name.hpp"

namespace kodama::analyzer {

using xml::Element;

namespace {

void collect_calls(const Element& element, std::vector<const Element*>& calls) {
  for (auto& child : element.children) {
    if (child.name == "SubTree") calls.push_back(&child);
    collect_calls(child, calls);
  }
}

}  // namespace

ir::Tree TreeAnalyzer::analyze(const Element& tree, const ir::KeyTypeTable* existing_keys) {
  const TreeInfo& info = check(tree);
  return expand(tree, info, existing_keys);
}

const TreeInfo& TreeAnalyzer::check(const Element& tree) {
  const SourceFile& source = context_.source;
  const std::string& id = *tree.attribute("id");
  if (auto found = context_.trees.find(id); found != context_.trees.end()) return found->second;

  context_.call_stack.push_back(id);

  std::vector<const Element*> calls;
  collect_calls(tree, calls);

  for (auto* call : calls) {
    const std::string* callee_id = call->attribute("id");
    if (!callee_id) continue;

    const Element& callee = source.tree(*callee_id, *call);
    if (std::find(context_.call_stack.begin(), context_.call_stack.end(), *callee_id) != context_.call_stack.end()) {
      source.fail(*call, "recursive SubTree '" + *callee_id + "'");
    }

    TreeAnalyzer(context_).check(callee);
  }

  context_.call_stack.pop_back();

  TreeContext tree_context(context_);
  TreeParts parts = source.parts(tree);
  for (auto* element : parts.variables) VariableAnalyzer(tree_context).analyze(*element);

  // usage.codes が指すスクリプトを生かしておくため、シグネチャを作るまで持つ
  auto body = NodeAnalyzer(tree_context).analyze(*parts.body, Scope{}, "");

  TreeInfo info;
  info.signature = SignatureBuilder(tree_context).build();
  info.variables = std::move(tree_context.variables);
  return context_.trees.emplace(id, std::move(info)).first->second;
}

ir::Tree TreeAnalyzer::expand(const Element& tree, const TreeInfo& info, const ir::KeyTypeTable* existing_keys) {
  TreeContext tree_context(context_);
  Expansion& expansion = tree_context.expansion.emplace();

  Scope scope;
  scope.signature = &info.signature;
  expansion.bind(scope, info);

  ir::Tree out;
  out.root = NodeAnalyzer(tree_context).analyze(*context_.source.parts(tree).body, scope, "");
  out.signature = info.signature;
  out.variables = std::move(expansion.variables);

  if (existing_keys) check_entry(info, expansion, *existing_keys);

  for (auto& [key, entry] : expansion.keys) {
    if (!entry.type) continue;

    out.keys[key] = entry.type;

    script::Type type = script_type_of(*entry.type);
    if (type != script::Type::Unknown) out.environment[key] = {type, true};
  }

  return out;
}

void TreeAnalyzer::check_entry(const TreeInfo& info, Expansion& expansion, const ir::KeyTypeTable& existing_keys) {
  const SourceFile& source = context_.source;

  for (auto& [key, entry] : info.signature.root_keys) {
    auto own = info.signature.keys.find(key);
    if (own == info.signature.keys.end() || compatible(own->second, entry)) continue;

    source.fail(
        entry.location, "'@" + key + "' is " + describe(entry) + " here, but " + describe(own->second) + " in " + source.where(own->second.location));
  }

  for (auto& [key, entry] : expansion.keys) {
    auto existing = existing_keys.find(key);
    if (existing == existing_keys.end() || !entry.type) continue;

    ir::Signature::Key slot{existing->second, true, false, {}};
    if (!compatible(entry, slot)) {
      source.fail(entry.location, "'" + key + "' is " + describe(entry) + " here, but " + type_name(*existing->second) + " in the blackboard");
    }

    // スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
    entry.type = existing->second;
    entry.exact = true;
  }
}

}  // namespace kodama::analyzer
