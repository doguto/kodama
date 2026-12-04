#include "compiler/analyzer/node/subtree_analyzer.hpp"

#include <algorithm>
#include <set>

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/key_type.hpp"
#include "compiler/analyzer/node_analyzer.hpp"
#include "compiler/analyzer/tree_analyzer.hpp"
#include "compiler/analyzer/tree_parts.hpp"

namespace kodama::analyzer {

using xml::Element;

std::unique_ptr<ir::Node> SubTreeAnalyzer::analyze(const Element& element, const Scope& scope, const std::string& path, const std::string& name) {
  const std::string* id = element.attribute("id");
  if (!id) fail(element, "<SubTree> requires 'id'");
  if (!element.children.empty()) fail(element, "<SubTree> must not have children");

  if (context_.expansion) return expand(element, *id, scope, path);
  return check(element, *id, name);
}

std::unique_ptr<ir::Node> SubTreeAnalyzer::check(const Element& element, const std::string& id, const std::string& name) {
  GlobalContext& global = context_.global;
  const std::vector<std::string>& call_stack = global.call_stack;
  if (std::find(call_stack.begin(), call_stack.end(), id) != call_stack.end()) fail(element, "recursive SubTree '" + id + "'");

  KeyUsage& usage = context_.usage;
  const ir::Signature& callee = TreeAnalyzer(global).analyze_signature(global.tree(id, element)).signature;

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

  // 呼び出し先の中身は見ないので、場所だけ埋める
  auto out = std::make_unique<ir::Action>();
  out->name = name;
  out->location = element.location;
  out->type = element.name;
  return out;
}

std::unique_ptr<ir::Node> SubTreeAnalyzer::expand(const Element& element, const std::string& id, const Scope& scope, const std::string& path) {
  Expansion& expansion = *context_.expansion;
  const TreeInfo& info = context_.global.trees.find(id)->second;
  const std::string* given_name = element.attribute("name");
  const std::string& call_name = given_name ? *given_name : id;

  Scope inner;
  inner.parent = &scope;
  inner.prefix = scope.prefix + call_name + "#" + std::to_string(++expansion.calls[id]) + "/";
  inner.signature = &info.signature;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "id" || attribute_name == "name") continue;

    if (attribute_name == "_autoremap") {
      inner.autoremap = attribute_value == "true";
      continue;
    }

    inner.arguments.emplace_back(attribute_name, scope.value(attribute_value));
  }

  expansion.bind(inner, info);

  return NodeAnalyzer(context_).analyze(*tree_parts(context_.global.tree(id, element)).body, inner, path + call_name + "/");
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
