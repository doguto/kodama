#include "builder/analyzer/node/if_else_analyzer.hpp"

#include <utility>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "builder/ir/if_else.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> IfElseAnalyzer::analyze(const xml::Element& element) const {
  check_attributes(element, {"if"});
  if (element.children.size() != 2) fail(element, "<IfElse> must have exactly two children (then and else)");

  script::ExpressionPointer condition = ScriptBuilder(context_).build_condition(element);
  return std::make_unique<ir::IfElse>(
      element.name, element.location, std::move(condition), NodeAnalyzer(context_).analyze_children(element));
}

}  // namespace kodama::builder
