#include "builder/analyzer/diagnostics.hpp"

#include <algorithm>
#include <charconv>

#include "kodama/core/status.hpp"

namespace kodama::builder {

void fail(const Location& location, const std::string& message) { throw Error(to_string(location) + ": " + message); }

void fail(const xml::Element& element, const std::string& message) { fail(element.location, message); }

void fail_unknown_attribute(const xml::Element& element, const std::string& attribute_name) {
  fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
}

const std::string& require_attribute(const xml::Element& element, const std::string_view key) {
  const std::string* value = element.get_attribute_value(key);
  if (!value) fail(element, "<" + element.name + "> requires '" + std::string(key) + "'");
  return *value;
}

void check_attributes(const xml::Element& element, const std::initializer_list<std::string_view> allowed_keys) {
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (std::find(allowed_keys.begin(), allowed_keys.end(), attribute_name) == allowed_keys.end()) {
      fail_unknown_attribute(element, attribute_name);
    }
  }
}

void require_only_child(const xml::Element& element) {
  if (element.children.size() != 1) fail(element, "<" + element.name + "> must have exactly one child");
}

int32_t require_children(const xml::Element& element) {
  if (element.children.empty()) fail(element, "<" + element.name + "> must have at least one child");
  return (int32_t)element.children.size();
}

std::optional<int32_t> parse_integer(const std::string_view text) {
  int32_t value = 0;
  const char* text_end = text.data() + text.size();
  const auto [parsed_end, error_code] = std::from_chars(text.data(), text_end, value);
  if (error_code != std::errc() || parsed_end != text_end) return std::nullopt;
  return value;
}

int32_t require_integer(const xml::Element& element, const std::string& attribute_name, const std::string& attribute_value) {
  const std::optional<int32_t> value = parse_integer(attribute_value);
  if (!value) fail(element, "<" + element.name + "> " + attribute_name + "=\"" + attribute_value + "\" is not an integer");
  return *value;
}

}  // namespace kodama::builder
