#include "builder/analyzer/node/if_analyzer.hpp"

#include <utility>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/attribute_reader.hpp"
#include "builder/analyzer/node/node_analyzer.hpp"
#include "builder/analyzer/script_builder.hpp"
#include "builder/ir/if.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> IfAnalyzer::analyze(const xml::Element& element) const {
  check_attributes(element, {"if", "else"});
  require_only_child(element);

  const Status otherwise = read_otherwise(element, Status::Success);
  script::ExpressionPointer condition = ScriptBuilder(context_).build_condition(element);
  return std::make_unique<ir::If>(
      element.name, element.location, std::move(condition), otherwise, NodeAnalyzer(context_).analyze_only_child(element));
}

}  // namespace kodama::builder
