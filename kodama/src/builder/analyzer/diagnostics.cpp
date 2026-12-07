#include "builder/analyzer/diagnostics.hpp"

#include <ranges>

#include "kodama/core/status.hpp"

namespace kodama::builder {

void fail(const Location& location, const std::string& message) { throw Error(to_string(location) + ": " + message); }

void fail(const xml::Element& element, const std::string& message) { fail(element.location, message); }

const std::string& require_attribute(const xml::Element& element, const std::string_view key) {
  const std::string* value = element.get_attribute_value(key);
  if (!value) fail(element, "<" + element.name + "> requires '" + std::string(key) + "'");
  return *value;
}

void check_attributes(const xml::Element& element, const std::initializer_list<std::string_view> allowed_keys) {
  for (const auto &attribute_name: element.attributes | std::views::keys) {
    bool ok = false;
    for (const auto allowed : allowed_keys) ok |= attribute_name == allowed;
    if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
  }
}

}  // namespace kodama::builder
