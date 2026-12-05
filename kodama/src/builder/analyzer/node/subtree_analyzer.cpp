#include "builder/analyzer/node/subtree_analyzer.hpp"

#include <algorithm>
#include <set>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/key_type.hpp"
#include "builder/analyzer/node_copier.hpp"
#include "builder/analyzer/scope.hpp"
#include "builder/analyzer/tree_analyzer.hpp"
#include "builder/helper/key_notation_helper.hpp"

namespace kodama::builder {

using xml::Element;

std::unique_ptr<ir::Node> SubTreeAnalyzer::analyze(const Element& element) {
  const std::string* id = element.get_attribute_value("id");
  if (!id) fail(element, "<SubTree> requires 'id'");
  if (!element.children.empty()) fail(element, "<SubTree> must not have children");

  GlobalContext& global = context_.global;
  const std::vector<std::string>& call_stack = global.call_stack;
  if (std::find(call_stack.begin(), call_stack.end(), *id) != call_stack.end()) fail(element, "recursive SubTree '" + *id + "'");

  auto definition = global.definitions.find(*id);
  if (definition == global.definitions.end()) fail(element, "unknown tree '" + *id + "'");

  const AnalyzedTree& callee = TreeAnalyzer(global).analyze(*definition->second);

  // 非公開キーの接頭辞とノード名には、name（無ければ id）を使う。番号も name ごとに数え、
  // id の違う呼び出しが同じ name でも接頭辞が重ならないようにする
  const std::string* given_name = element.get_attribute_value("name");
  const std::string name = given_name ? *given_name : *id;

  Scope scope;
  scope.prefix = name + "#" + std::to_string(++context_.calls[name]) + "/";
  scope.signature = &callee.signature;

  // 引数を呼び出し先のシグネチャと照らし合わせ、呼び出し側のキーの使われ方に加える
  KeyUsage& usage = context_.usage;
  std::set<std::string, std::less<>> given;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "id" || attribute_name == "name") continue;

    if (attribute_name == "_autoremap") {
      if (attribute_value != "true" && attribute_value != "false") fail(element, "_autoremap must be true or false");
      scope.autoremap = attribute_value == "true";
      continue;
    }

    auto found = callee.signature.keys.find(attribute_name);
    if (found == callee.signature.keys.end()) fail(element, "tree '" + *id + "' has no key '" + attribute_name + "'");

    given.insert(attribute_name);
    scope.arguments.emplace_back(attribute_name, attribute_value);
    const ir::Signature::Key& key = found->second;

    if (is_key(attribute_value)) {
      std::string target = strip_braces(attribute_value);

      if (is_root_key(target)) {
        add_root_key(strip_root_mark(target), key, element.location);
        continue;
      }

      if (key.exact || !key.type) usage.key_uses.push_back({target, key.type, element.location});
      else usage.script_uses.push_back({target, script_type_of(*key.type), element.location});

      if (key.written) usage.written.insert(target);
      continue;
    }

    const std::string description = "key '" + attribute_name + "' of tree '" + *id + "'";
    if (key.written) fail(element, "cannot pass the literal '" + attribute_value + "' to " + description + ", which the tree writes");
    if (!key.type) continue;

    if (!key.type->parse) fail(element, description + " is " + describe(key) + ", which cannot be written as a literal");

    if (!global.literals.readable(*key.type, attribute_value)) {
      fail(element, description + ": cannot read '" + attribute_value + "' as " + describe(key));
    }
  }

  for (auto& [key, entry] : callee.signature.root_keys) add_root_key(key, entry, entry.location);

  if (scope.autoremap) {
    for (auto& [key, entry] : callee.signature.keys) {
      if (given.count(key) || key[0] == '_') continue;

      if (entry.exact || !entry.type) usage.key_uses.push_back({key, entry.type, element.location});
      else usage.script_uses.push_back({key, script_type_of(*entry.type), element.location});

      if (entry.written) usage.written.insert(key);
    }
  }

  // 呼び出し先の展開済みの木を複製し、キーを呼び出し側のものに付け替えて埋め込む
  for (auto& [key, entry] : callee.keys) {
    std::string resolved = scope.resolve(key);
    if (is_key(resolved)) merge_key(context_.inlined_keys, strip_braces(resolved), entry);
  }

  // 呼び出し側につながった変数の初期値は、呼び出し側が決める
  for (auto& variable : callee.variables) {
    std::string resolved = scope.resolve(variable.name);
    if (resolved != "{" + scope.prefix + variable.name + "}") continue;

    ir::Variable renamed = variable;
    renamed.name = strip_braces(resolved);
    context_.inlined_variables.push_back(std::move(renamed));
  }

  NodeCopier copier([&](const std::string& key) { return scope.resolve(key); }, &callee.signature, name + "/");
  return copier.copy(*callee.root);
}

void SubTreeAnalyzer::add_root_key(const std::string& key, const ir::Signature::Key& entry, Location location) {
  ir::Signature::Key added = entry;
  added.location = location;

  auto [found, inserted] = context_.usage.root_keys.emplace(key, added);
  if (inserted) return;

  if (!compatible(found->second, added)) {
    fail(
        location,
        "'@" + key + "' is " + describe(added) + " here, but " + describe(found->second) + " in " + to_string(found->second.location));
  }

  found->second.written |= added.written;
  if (!found->second.type || (added.exact && !found->second.exact)) {
    found->second.type = added.type;
    found->second.exact = added.exact;
  }
}

}  // namespace kodama::builder
