#include "compiler/analyzer/diagnostics.hpp"

#include <ranges>

#include "kodama/core/status.hpp"

namespace kodama::analyzer {

void fail(const Location& location, const std::string& message) { throw Error(to_string(location) + ": " + message); }

void fail(const xml::Element& element, const std::string& message) { fail(element.location, message); }

void allow_attributes(const xml::Element& element, std::initializer_list<std::string_view> keys) {
  for (const auto &attribute_name: element.attributes | std::views::keys) {
    bool ok = attribute_name == "name";
    for (const auto allowed : keys) ok |= attribute_name == allowed;
    if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
  }
}

}  // namespace kodama::analyzer
