#include "builder/analyzer/node/if_analyzer.hpp"

#include <charconv>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "kodama/core/status.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> IfAnalyzer::analyze(const xml::Element& element) {
  const bool is_while = element.name == "While";
  if (is_while) check_attributes(element, {"if", "else", "loop_count"});
  else check_attributes(element, {"if", "else"});
  if (element.children.size() != 1) fail(element, "<" + element.name + "> must have exactly one child");

  Status otherwise = is_while ? Status::Failure : Status::Success;
  if (const std::string* else_value = element.get_attribute_value("else")) {
    if (*else_value == "Failure" || *else_value == "FAILURE") otherwise = Status::Failure;
    else if (*else_value == "Success" || *else_value == "SUCCESS") otherwise = Status::Success;
    else fail(element, "<" + element.name + "> else must be Success or Failure");
  }

  int32_t loop_count = -1;
  if (const std::string* loop_count_value = is_while ? element.get_attribute_value("loop_count") : nullptr) {
    const char* text_end = loop_count_value->data() + loop_count_value->size();
    auto [parsed_end, error_code] = std::from_chars(loop_count_value->data(), text_end, loop_count);
    if (error_code != std::errc() || parsed_end != text_end || loop_count == 0 || loop_count < -1) {
      fail(element, "<While> loop_count must be -1 (endless) or a positive integer");
    }
  }

  auto out = std::make_unique<ir::Decorator>();
  out->name = element.name;
  out->location = element.location;
  out->kind = is_while ? Kind::While : Kind::If;
  if (is_while) out->parameter = loop_count;
  out->second_parameter = static_cast<int32_t>(otherwise);
  out->condition = ScriptBuilder(context_).build_code(element, "if", true);
  out->child = NodeAnalyzer(context_).analyze(element.children[0]);
  return out;
}

}  // namespace kodama::builder
