#include "compiler/analyzer/scope.hpp"

namespace kodama::analyzer {

std::string Scope::resolve(const std::string& key) const {
  if (!key.empty() && key[0] == '@') return "{" + key.substr(1) + "}";

  for (auto& [argument_key, argument_value] : arguments) {
    if (argument_key == key) return argument_value;
  }

  // BT.CPP と同じく、_ で始まるキーは _autoremap でもつながない
  if (autoremap && parent && (key.empty() || key[0] != '_')) return parent->resolve(key);

  return "{" + prefix + key + "}";
}

std::string Scope::value(const std::string& raw) const {
  if (is_key(raw)) return resolve(strip_braces(raw));
  return raw;
}

}  // namespace kodama::analyzer
