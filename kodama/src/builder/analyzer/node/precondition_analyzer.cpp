#include "builder/analyzer/node/precondition_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "kodama/core/status.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> PreconditionAnalyzer::analyze(
    const xml::Element& element, const std::string& name) {
  const bool is_if = element.name == "If";
  if (is_if) allow_attributes(element, {"if"});
  else allow_attributes(element, {"if", "else"});
  if (element.children.size() != 1) fail(element, "<" + element.name + "> must have exactly one child");

  // If は偽なら子を飛ばす
  Status otherwise = is_if ? Status::Success : Status::Failure;
  if (const std::string* else_value = element.get_attribute_value("else")) {
    if (*else_value == "Failure" || *else_value == "FAILURE") otherwise = Status::Failure;
    else if (*else_value == "Success" || *else_value == "SUCCESS") otherwise = Status::Success;
    else fail(element, "<Precondition> else must be Success or Failure");
  }

  auto out = std::make_unique<ir::Decorator>();
  out->name = name;
  out->location = element.location;
  out->kind = Kind::Precondition;
  out->second_parameter = static_cast<int32_t>(otherwise);
  out->condition = ScriptBuilder(context_).code(element, "if", true);
  out->child = NodeAnalyzer(context_).analyze(element.children[0]);
  return out;
}

}  // namespace kodama::builder
