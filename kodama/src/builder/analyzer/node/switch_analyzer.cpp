#include "builder/analyzer/node/switch_analyzer.hpp"

#include <charconv>
#include <regex>
#include <vector>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> SwitchAnalyzer::analyze(const xml::Element& element, const std::string& name) {

  // SwitchN の N（case の数）。Switch なら決めない
  static const std::regex switch_pattern("Switch([0-9]*)");
  std::smatch match;
  if (!std::regex_match(element.name, match, switch_pattern)) fail(element, "unknown element <" + element.name + ">");

  int expect = -1;
  if (match[1].length() > 0) {
    const std::string digits = match[1];
    auto [parsed_end, error_code] = std::from_chars(digits.data(), digits.data() + digits.size(), expect);
    if (error_code != std::errc() || expect < 1) fail(element, "unknown element <" + element.name + ">");
  }

  const std::string* variable = element.get_attribute_value("variable");
  if (!variable) fail(element, "<" + element.name + "> requires 'variable'");

  std::vector<const std::string*> cases;
  for (int case_number = 1;; case_number++) {
    const std::string* case_value = element.get_attribute_value("case_" + std::to_string(case_number));
    if (!case_value) break;
    cases.push_back(case_value);
  }

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    bool ok = attribute_name == "name" || attribute_name == "variable";
    for (size_t case_index = 0; case_index < cases.size(); case_index++) ok |= attribute_name == "case_" + std::to_string(case_index + 1);
    if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
  }

  if (cases.empty()) fail(element, "<" + element.name + "> requires case_1");

  if (expect > 0 && (int)cases.size() != expect) {
    fail(element, "<" + element.name + "> requires case_1 .. case_" + std::to_string(expect));
  }

  if (element.children.size() != cases.size() + 1) {
    fail(element, "<" + element.name + "> needs " + std::to_string(cases.size() + 1) + " children (one per case and a default)");
  }

  auto out = std::make_unique<ir::Control>();
  out->name = name;
  out->location = element.location;
  out->kind = Kind::Switch;
  out->parameter = (int32_t)cases.size();

  for (auto* case_value : cases) out->cases.push_back(ScriptBuilder(context_).case_condition(*variable, *case_value, element.location));
  for (auto& child : element.children) out->children.push_back(NodeAnalyzer(context_).analyze(child));
  return out;
}

}  // namespace kodama::builder
