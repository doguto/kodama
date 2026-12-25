#include "builder/analyzer/node/while_analyzer.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "builder/ir/while.hpp"

namespace kodama::builder {

namespace {

int32_t read_loop_count(const xml::Element& element) {
  const std::string* value = element.get_attribute_value("loop_count");
  if (!value) return -1;

  const std::optional<int32_t> loop_count = parse_integer(*value);
  if (!loop_count || *loop_count == 0 || *loop_count < -1) fail(element, "<While> loop_count must be -1 (endless) or a positive integer");
  return *loop_count;
}

}  // namespace

std::unique_ptr<ir::Node> WhileAnalyzer::analyze(const xml::Element& element) const {
  check_attributes(element, {"if", "else", "loop_count"});
  require_only_child(element);

  const Status otherwise = read_otherwise(element, Status::Failure);
  const int32_t loop_count = read_loop_count(element);
  script::ExpressionPointer condition = ScriptBuilder(context_).build_condition(element);
  return std::make_unique<ir::While>(
      element.name, element.location, std::move(condition), otherwise, loop_count, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
