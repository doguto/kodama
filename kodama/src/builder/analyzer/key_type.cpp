#include "builder/analyzer/key_type.hpp"

#include <cstdint>

#include "builder/type_name.hpp"
#include "script/check/slot_kind.hpp"

namespace kodama::builder {

script::Type script_type_of(const SlotType& type) { return script::type_of(script::slot_kind(type)); }

const SlotType& canonical_type(script::Type type) {
  switch (type) {
    case script::Type::Integer: return slot_type<int64_t>();
    case script::Type::Float: return slot_type<double>();
    case script::Type::Boolean: return slot_type<bool>();
    default: return slot_type<std::string>();
  }
}

bool compatible(const ir::Signature::Key& left, const ir::Signature::Key& right) {
  if (!left.type || !right.type) return true;
  if (left.exact && right.exact) return *left.type->type == *right.type->type;
  return script_type_of(*left.type) == script_type_of(*right.type);
}

void merge_key(std::map<std::string, ir::Signature::Key, std::less<>>& keys, const std::string& key, const ir::Signature::Key& entry) {
  auto [found, inserted] = keys.emplace(key, entry);

  if (inserted) return;
  if (found->second.type && !(entry.exact && !found->second.exact)) return;

  found->second = entry;
}

std::string describe(const ir::Signature::Key& key) {
  if (key.exact) return type_name(*key.type);
  return script::type_name(script_type_of(*key.type));
}

}  // namespace kodama::builder
