#include "builder/analyzer/node/switch_analyzer.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "builder/ir/switch.hpp"

namespace kodama::builder {

namespace {

constexpr std::string_view switch_name = "Switch";

// SwitchN の case の数。Switch なら決めない
std::optional<int32_t> expected_case_count(const xml::Element& element) {
  const std::string_view digits = std::string_view(element.name).substr(switch_name.size());
  if (digits.empty()) return std::nullopt;

  const std::optional<int32_t> count = parse_integer(digits);
  if (!count || *count < 1) fail(element, "unknown element <" + element.name + ">");
  return count;
}

// case_1 から順に、途切れるまで
std::vector<std::string> read_cases(const xml::Element& element) {
  std::vector<std::string> cases;
  while (const std::string* value = element.get_attribute_value("case_" + std::to_string(cases.size() + 1))) cases.push_back(*value);

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    bool known = attribute_name == "variable";
    for (size_t index = 0; index < cases.size(); index++) known |= attribute_name == "case_" + std::to_string(index + 1);
    if (!known) fail_unknown_attribute(element, attribute_name);
  }

  return cases;
}

}  // namespace

bool SwitchAnalyzer::is_switch(const std::string_view name) {
  if (!name.starts_with(switch_name)) return false;

  const std::string_view digits = name.substr(switch_name.size());
  return std::all_of(digits.begin(), digits.end(), [](const char character) { return character >= '0' && character <= '9'; });
}

std::unique_ptr<ir::Node> SwitchAnalyzer::analyze(const xml::Element& element) const {
  const std::optional<int32_t> expected = expected_case_count(element);
  const std::string& variable = require_attribute(element, "variable");
  const std::vector<std::string> case_values = read_cases(element);

  if (case_values.empty()) fail(element, "<" + element.name + "> requires case_1");
  if (expected && (int32_t)case_values.size() != *expected) {
    fail(element, "<" + element.name + "> requires case_1 .. case_" + std::to_string(*expected));
  }
  if (element.children.size() != case_values.size() + 1) {
    fail(element, "<" + element.name + "> needs " + std::to_string(case_values.size() + 1) + " children (one per case and a default)");
  }

  std::vector<script::ExpressionPointer> cases;
  for (const std::string& value : case_values) {
    cases.push_back(ScriptBuilder(context_).build_case_condition(variable, value, element.location));
  }

  return std::make_unique<ir::Switch>(element.name, element.location, std::move(cases), NodeAnalyzer(context_).analyze_children(element));
}

}  // namespace kodama::builder
