#include "builder/analyzer/node/attribute_reader.hpp"

#include <optional>

#include "builder/analyzer/diagnostics.hpp"

namespace kodama::builder {

int32_t read_parameter(const xml::Element& element, const std::string& name, const std::string& alternative) {
  std::optional<int32_t> parameter;
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name != name && attribute_name != alternative) fail_unknown_attribute(element, attribute_name);
    parameter = require_integer(element, attribute_name, attribute_value);
  }

  if (!parameter) fail(element, "<" + element.name + "> requires '" + name + "'");
  return *parameter;
}

Status read_otherwise(const xml::Element& element, const Status default_status) {
  const std::string* value = element.get_attribute_value("else");
  if (!value) return default_status;
  if (*value == "Failure" || *value == "FAILURE") return Status::Failure;
  if (*value == "Success" || *value == "SUCCESS") return Status::Success;
  fail(element, "<" + element.name + "> else must be Success or Failure");
}

int32_t resolve_threshold(const xml::Element& element, const int32_t count, const int32_t default_threshold) {
  const int32_t child_count = (int32_t)element.children.size();

  int32_t threshold = default_threshold;
  if (count > 0) threshold = count;
  if (count < 0) threshold = child_count + count + 1;

  // 範囲の外だと、決着が付かないか、子を tick する前に決まってしまう
  if (threshold < 1 || threshold > child_count) {
    fail(element, "<" + element.name + "> thresholds must be between 1 and the number of children (" + std::to_string(child_count) + ")");
  }
  return threshold;
}

}  // namespace kodama::builder
