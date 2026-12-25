#include "builder/analyzer/node/decorator_analyzer.hpp"

#include <cstdint>
#include <optional>
#include <string>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/ir/delay.hpp"
#include "builder/ir/repeat.hpp"
#include "builder/ir/retry.hpp"
#include "builder/ir/timeout.hpp"

namespace kodama::builder {

namespace {

// ただ1つの必須の整数属性を読む。alternative は BT.CPP での属性名
int32_t read_parameter(const xml::Element& element, const std::string& name, const std::string& alternative) {
  std::optional<int32_t> parameter;
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name != name && attribute_name != alternative) fail_unknown_attribute(element, attribute_name);
    parameter = require_integer(element, attribute_name, attribute_value);
  }

  if (!parameter) fail(element, "<" + element.name + "> requires '" + name + "'");
  return *parameter;
}

}  // namespace

std::unique_ptr<ir::Node> DecoratorAnalyzer::analyze(const xml::Element& element, const ir::DecoratorKind kind) const {
  check_attributes(element, {});
  return std::make_unique<ir::Decorator>(element.name, element.location, kind, NodeAnalyzer(context_).analyze_only_child(element));
}

std::unique_ptr<ir::Node> DecoratorAnalyzer::analyze_repeat(const xml::Element& element) const {
  const int32_t cycles = read_parameter(element, "cycles", "num_cycles");
  return std::make_unique<ir::Repeat>(element.name, element.location, cycles, NodeAnalyzer(context_).analyze_only_child(element));
}

std::unique_ptr<ir::Node> DecoratorAnalyzer::analyze_retry(const xml::Element& element) const {
  const int32_t attempts = read_parameter(element, "attempts", "num_attempts");
  return std::make_unique<ir::Retry>(element.name, element.location, attempts, NodeAnalyzer(context_).analyze_only_child(element));
}

std::unique_ptr<ir::Node> DecoratorAnalyzer::analyze_timeout(const xml::Element& element) const {
  const int32_t milliseconds = read_parameter(element, "milliseconds", "msec");
  return std::make_unique<ir::Timeout>(element.name, element.location, milliseconds, NodeAnalyzer(context_).analyze_only_child(element));
}

std::unique_ptr<ir::Node> DecoratorAnalyzer::analyze_delay(const xml::Element& element) const {
  const int32_t milliseconds = read_parameter(element, "milliseconds", "delay_msec");
  return std::make_unique<ir::Delay>(element.name, element.location, milliseconds, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
