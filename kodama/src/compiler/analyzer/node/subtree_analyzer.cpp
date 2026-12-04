#include "compiler/analyzer/node/subtree_analyzer.hpp"

#include <algorithm>
#include <set>

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/key_type.hpp"
#include "compiler/analyzer/node_copier.hpp"
#include "compiler/analyzer/scope.hpp"
#include "compiler/analyzer/tree_analyzer.hpp"

namespace kodama::analyzer {

using xml::Element;

std::unique_ptr<ir::Node> SubTreeAnalyzer::analyze(const Element& element) {
  const std::string* id = element.get_attribute_value("id");
  if (!id) fail(element, "<SubTree> requires 'id'");
  if (!element.children.empty()) fail(element, "<SubTree> must not have children");

  GlobalContext& global = context_.global;
  const std::vector<std::string>& call_stack = global.call_stack;
  if (std::find(call_stack.begin(), call_stack.end(), *id) != call_stack.end()) fail(element, "recursive SubTree '" + *id + "'");

  const AnalyzedTree& callee = TreeAnalyzer(global).analyze(global.tree(*id, element));
  check(element, *id, callee.signature);
  const std::string* given_name = element.get_attribute_value("name");
  return inline_callee(element, *id, given_name ? *given_name : *id, callee);
}

void SubTreeAnalyzer::check(const Element& element, const std::string& id, const ir::Signature& callee) {
  KeyUsage& usage = context_.usage;

  bool autoremap = false;
  std::set<std::string, std::less<>> given;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "id" || attribute_name == "name") continue;

    if (attribute_name == "_autoremap") {
      if (attribute_value != "true" && attribute_value != "false") fail(element, "_autoremap must be true or false");
      autoremap = attribute_value == "true";
      continue;
    }

    auto found = callee.keys.find(attribute_name);
    if (found == callee.keys.end()) fail(element, "tree '" + id + "' has no key '" + attribute_name + "'");

    given.insert(attribute_name);
    const ir::Signature::Key& key = found->second;

    if (is_key(attribute_value)) {
      std::string target = strip_braces(attribute_value);

      if (!target.empty() && target[0] == '@') {
        add_root_key(target.substr(1), key, element.location);
        continue;
      }

      if (key.exact || !key.type) usage.key_uses.push_back({target, key.type, element.location});
      else usage.script_uses.push_back({target, script_type_of(*key.type), element.location});

      if (key.written) usage.written.insert(target);
      continue;
    }

    const std::string description = "key '" + attribute_name + "' of tree '" + id + "'";
    if (key.written) fail(element, "cannot pass the literal '" + attribute_value + "' to " + description + ", which the tree writes");
    if (!key.type) continue;

    if (!key.type->parse) fail(element, description + " is " + describe(key) + ", which cannot be written as a literal");

    if (!context_.global.literals.readable(*key.type, attribute_value)) {
      fail(element, description + ": cannot read '" + attribute_value + "' as " + describe(key));
    }
  }

  for (auto& [key, entry] : callee.root_keys) add_root_key(key, entry, entry.location);

  if (autoremap) {
    for (auto& [key, entry] : callee.keys) {
      if (given.count(key) || key[0] == '_') continue;

      if (entry.exact || !entry.type) usage.key_uses.push_back({key, entry.type, element.location});
      else usage.script_uses.push_back({key, script_type_of(*entry.type), element.location});

      if (entry.written) usage.written.insert(key);
    }
  }
}

std::unique_ptr<ir::Node> SubTreeAnalyzer::inline_callee(
    const Element& element, const std::string& id, const std::string& name, const AnalyzedTree& callee) {
  Scope scope;
  scope.prefix = name + "#" + std::to_string(++context_.calls[id]) + "/";
  scope.signature = &callee.signature;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "id" || attribute_name == "name") continue;

    if (attribute_name == "_autoremap") {
      scope.autoremap = attribute_value == "true";
      continue;
    }

    scope.arguments.emplace_back(attribute_name, attribute_value);
  }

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

}  // namespace kodama::analyzer
