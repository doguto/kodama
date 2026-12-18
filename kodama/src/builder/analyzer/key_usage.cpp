#include "builder/analyzer/key_usage.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/key_type.hpp"
#include "builder/helper/key_notation_helper.hpp"

namespace kodama::builder {

void KeyUsage::add_root_key(const std::string& key, const ir::Signature::Key& entry, Location location) {
  ir::Signature::Key added = entry;
  added.location = location;

  auto [found, inserted] = root_keys.emplace(key, added);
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

void add_use(KeyUsage& usage, const NodeSchema::Use& use, Location location) {
  if (is_root_key(use.key)) {
    usage.add_root_key(strip_root_mark(use.key), ir::Signature::Key{use.type, true, use.output, location}, location);
    return;
  }

  usage.key_uses.push_back({use.key, use.type, location});
  if (use.output) usage.written.insert(use.key);
}

}  // namespace kodama::builder
