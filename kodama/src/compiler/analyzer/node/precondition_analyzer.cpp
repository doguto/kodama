#include "compiler/analyzer/node/precondition_analyzer.hpp"

#include "compiler/analyzer/node_analyzer.hpp"
#include "compiler/analyzer/script_builder.hpp"
#include "kodama/core/status.hpp"

namespace kodama::analyzer {

std::unique_ptr<ir::Node> PreconditionAnalyzer::analyze(
    const xml::Element& element, const Scope& scope, const std::string& path, const std::string& name) {
  context_.source().allow_attributes(element, {"if", "else"});
  if (element.children.size() != 1) context_.source().fail(element, "<Precondition> must have exactly one child");

  Status otherwise = Status::Failure;
  if (const std::string* else_value = element.attribute("else")) {
    if (*else_value == "Failure" || *else_value == "FAILURE") otherwise = Status::Failure;
    else if (*else_value == "Success" || *else_value == "SUCCESS") otherwise = Status::Success;
    else context_.source().fail(element, "<Precondition> else must be Success or Failure");
  }

  auto out = std::make_unique<ir::Decorator>();
  out->name = name;
  out->location = element.location;
  out->kind = Kind::Precondition;
  out->second_parameter = static_cast<int32_t>(otherwise);
  out->condition = ScriptBuilder(context_).code(element, "if", true, scope);
  out->child = NodeAnalyzer(context_).analyze(element.children[0], scope, path);
  return out;
}

}  // namespace kodama::analyzer
