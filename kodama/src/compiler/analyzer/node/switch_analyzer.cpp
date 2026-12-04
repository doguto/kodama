#include "compiler/analyzer/node/switch_analyzer.hpp"

#include <charconv>
#include <vector>

#include "compiler/analyzer/node_analyzer.hpp"
#include "compiler/analyzer/script_builder.hpp"

namespace kodama::analyzer {

std::unique_ptr<ir::Node> SwitchAnalyzer::analyze(const xml::Element& element, const Scope& scope, const std::string& path, const std::string& name) {
  const SourceFile& source = context_.source();

  int expect = -1;
  if (element.name != "Switch") {
    std::string suffix = element.name.substr(6);
    const char* suffix_end = suffix.data() + suffix.size();
    auto [parsed_end, error_code] = std::from_chars(suffix.data(), suffix_end, expect);
    if (error_code != std::errc() || parsed_end != suffix_end || expect < 1) source.fail(element, "unknown element <" + element.name + ">");
  }

  const std::string* variable = element.attribute("variable");
  if (!variable) source.fail(element, "<" + element.name + "> requires 'variable'");

  std::vector<const std::string*> cases;
  for (int case_number = 1;; case_number++) {
    const std::string* case_value = element.attribute("case_" + std::to_string(case_number));
    if (!case_value) break;
    cases.push_back(case_value);
  }

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    bool ok = attribute_name == "name" || attribute_name == "variable";
    for (size_t case_index = 0; case_index < cases.size(); case_index++) ok |= attribute_name == "case_" + std::to_string(case_index + 1);
    if (!ok) source.fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
  }

  if (cases.empty()) source.fail(element, "<" + element.name + "> requires case_1");

  if (expect > 0 && (int)cases.size() != expect) {
    source.fail(element, "<" + element.name + "> requires case_1 .. case_" + std::to_string(expect));
  }

  if (element.children.size() != cases.size() + 1) {
    source.fail(element, "<" + element.name + "> needs " + std::to_string(cases.size() + 1) + " children (one per case and a default)");
  }

  auto out = std::make_unique<ir::Control>();
  out->name = name;
  out->location = element.location;
  out->kind = Kind::Switch;
  out->parameter = (int32_t)cases.size();

  for (auto* case_value : cases) out->cases.push_back(ScriptBuilder(context_).case_condition(*variable, *case_value, scope, element.location));
  for (auto& child : element.children) out->children.push_back(NodeAnalyzer(context_).analyze(child, scope, path));
  return out;
}

}  // namespace kodama::analyzer
