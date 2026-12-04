#include "compiler/analyzer/control_specification.hpp"

#include <charconv>
#include <string>
#include <utility>

namespace kodama::analyzer {

using xml::Element;

namespace {

int32_t integer(const SourceFile& source, const Element& element, const std::string& key, const std::string& text) {
  int32_t out = 0;
  const char* text_end = text.data() + text.size();
  auto [parsed_end, error_code] = std::from_chars(text.data(), text_end, out);

  if (error_code != std::errc() || parsed_end != text_end) {
    source.fail(element, "<" + element.name + "> " + key + "=\"" + text + "\" is not an integer");
  }

  return out;
}

}  // namespace

const ControlSpecification* control_specification(std::string_view tag) {
  static const std::pair<std::string_view, ControlSpecification> table[] = {
      {"Sequence", {Kind::Sequence, nullptr, nullptr, false, 0, 0}},
      {"SequenceWithMemory", {Kind::SequenceWithMemory, nullptr, nullptr, false, 0, 0}},
      {"ReactiveSequence", {Kind::ReactiveSequence, nullptr, nullptr, false, 0, 0}},
      {"Fallback", {Kind::Fallback, nullptr, nullptr, false, 0, 0}},
      {"ReactiveFallback", {Kind::ReactiveFallback, nullptr, nullptr, false, 0, 0}},
      {"Parallel", {Kind::Parallel, "success_count", "failure_count", false, 0, 0}},
      {"ParallelAll", {Kind::ParallelAll, "max_failures", nullptr, false, 1, 0}},
      {"Inverter", {Kind::Inverter, nullptr, nullptr, false, 0, 0}},
      {"ForceSuccess", {Kind::ForceSuccess, nullptr, nullptr, false, 0, 0}},
      {"ForceFailure", {Kind::ForceFailure, nullptr, nullptr, false, 0, 0}},
      {"Repeat", {Kind::Repeat, "cycles", nullptr, true, 0, 0, "num_cycles"}},
      {"Retry", {Kind::Retry, "attempts", nullptr, true, 0, 0, "num_attempts"}},
      {"RetryUntilSuccessful", {Kind::Retry, "attempts", nullptr, true, 0, 0, "num_attempts"}},
      {"Timeout", {Kind::Timeout, "milliseconds", nullptr, true, 0, 0, "msec"}},
      {"Delay", {Kind::Delay, "milliseconds", nullptr, true, 0, 0, "delay_msec"}},
      {"KeepRunningUntilFailure", {Kind::KeepRunningUntilFailure, nullptr, nullptr, false, 0, 0}},
  };

  for (auto& [tag_name, specification] : table) {
    if (tag_name == tag) return &specification;
  }

  return nullptr;
}

ControlParameters read_parameters(const SourceFile& source, const Element& element, const ControlSpecification& specification) {
  ControlParameters out{specification.first_default, specification.second_default};
  bool has_first = false;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "name") continue;

    const bool is_first = specification.first_parameter &&
                          (attribute_name == specification.first_parameter ||
                           (specification.first_alternative && attribute_name == specification.first_alternative));
    const bool is_second = specification.second_parameter && attribute_name == specification.second_parameter;

    if (is_first) {
      out.first = integer(source, element, attribute_name, attribute_value);
      has_first = true;
    } else if (is_second) {
      out.second = integer(source, element, attribute_name, attribute_value);
    } else {
      source.fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
    }
  }

  if (specification.first_required && !has_first) {
    source.fail(element, "<" + element.name + "> requires '" + specification.first_parameter + "'");
  }

  return out;
}

}  // namespace kodama::analyzer
