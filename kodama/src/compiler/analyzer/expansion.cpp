#include "compiler/analyzer/expansion.hpp"

namespace kodama::analyzer {

void Expansion::bind(const Scope& scope, const TreeInfo& callee) {
  auto add = [&](const std::string& key, const ir::Signature::Key& entry) {
    auto [found, inserted] = keys.emplace(key, entry);
    if (!inserted && (!found->second.type || (entry.exact && !found->second.exact))) found->second = entry;
  };

  for (auto& [key, entry] : callee.signature.keys) {
    std::string resolved = scope.value("{" + key + "}");
    if (is_key(resolved)) add(strip_braces(resolved), entry);
  }

  for (auto& [key, entry] : callee.signature.root_keys) add(key, entry);

  // 呼び出し側につながった変数の初期値は、呼び出し側が決める
  for (auto& variable : callee.variables) {
    std::string resolved = scope.value("{" + variable.name + "}");
    if (resolved != "{" + scope.prefix + variable.name + "}") continue;

    ir::Variable renamed = variable;
    renamed.name = strip_braces(resolved);
    variables.push_back(std::move(renamed));
  }
}

}  // namespace kodama::analyzer
