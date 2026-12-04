#include "compiler/analyzer/scope.hpp"

#include "compiler/helper/key_notation_helper.hpp"

namespace kodama::analyzer {

std::string Scope::resolve(const std::string& key) const {
  if (is_root_key(key)) return "{" + key + "}";
  if (!signature->keys.count(key)) return "{" + prefix + key + "}";

  for (auto& [argument_key, argument_value] : arguments) {
    if (argument_key == key) return argument_value;
  }

  // BT.CPP と同じく、_ で始まるキーは _autoremap でもつながない
  if (autoremap && key[0] != '_') return "{" + key + "}";

  return "{" + prefix + key + "}";
}

}  // namespace kodama::analyzer
