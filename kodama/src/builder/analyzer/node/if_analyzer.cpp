#include "builder/analyzer/node/if_analyzer.hpp"

#include <cstdint>
#include <optional>
#include <string>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "builder/ir/if.hpp"
#include "builder/ir/while.hpp"
#include "kodama/core/status.hpp"

namespace kodama::builder {

namespace {

void require_only_child(const xml::Element& element) {
  if (element.children.size() != 1) fail(element, "<" + element.name + "> must have exactly one child");
}

// 属性 else。条件が偽のときの Status
Status read_otherwise(const xml::Element& element, const Status default_status) {
  const std::string* value = element.get_attribute_value("else");
  if (!value) return default_status;
  if (*value == "Failure" || *value == "FAILURE") return Status::Failure;
  if (*value == "Success" || *value == "SUCCESS") return Status::Success;
  fail(element, "<" + element.name + "> else must be Success or Failure");
}

int32_t read_loop_count(const xml::Element& element) {
  const std::string* value = element.get_attribute_value("loop_count");
  if (!value) return -1;

  const std::optional<int32_t> loop_count = parse_integer(*value);
  if (!loop_count || *loop_count == 0 || *loop_count < -1) fail(element, "<While> loop_count must be -1 (endless) or a positive integer");
  return *loop_count;
}

}  // namespace

std::unique_ptr<ir::Node> IfAnalyzer::analyze_if(const xml::Element& element) const {
  check_attributes(element, {"if", "else"});
  require_only_child(element);

  const Status otherwise = read_otherwise(element, Status::Success);
  script::ExpressionPointer condition = ScriptBuilder(context_).build_condition(element);
  std::unique_ptr<ir::Node> child = NodeAnalyzer(context_).analyze_only_child(element);
  return std::make_unique<ir::If>(element.name, element.location, std::move(condition), otherwise, std::move(child));
}

std::unique_ptr<ir::Node> IfAnalyzer::analyze_while(const xml::Element& element) const {
  check_attributes(element, {"if", "else", "loop_count"});
  require_only_child(element);

  const Status otherwise = read_otherwise(element, Status::Failure);
  const int32_t loop_count = read_loop_count(element);
  script::ExpressionPointer condition = ScriptBuilder(context_).build_condition(element);
  std::unique_ptr<ir::Node> child = NodeAnalyzer(context_).analyze_only_child(element);
  return std::make_unique<ir::While>(element.name, element.location, std::move(condition), otherwise, loop_count, std::move(child));
}

}  // namespace kodama::builder
