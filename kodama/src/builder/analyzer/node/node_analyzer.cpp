#include "builder/analyzer/node/node_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/control_analyzer.hpp"
#include "builder/analyzer/node/decorator_analyzer.hpp"
#include "builder/analyzer/node/if_analyzer.hpp"
#include "builder/analyzer/node/if_else_analyzer.hpp"
#include "builder/analyzer/node/registered_node_analyzer.hpp"
#include "builder/analyzer/node/script_analyzer.hpp"
#include "builder/analyzer/node/subtree_analyzer.hpp"
#include "builder/analyzer/node/switch_analyzer.hpp"

namespace kodama::builder {

using ir::ControlKind;
using ir::DecoratorKind;

std::unique_ptr<ir::Node> NodeAnalyzer::analyze(const xml::Element& element) const {
  const std::string& name = element.name;

  if (name == "SubTree") return SubTreeAnalyzer(context_).analyze(element);

  if (name == "Sequence") return ControlAnalyzer(context_).analyze(element, ControlKind::Sequence);
  if (name == "SequenceWithMemory") return ControlAnalyzer(context_).analyze(element, ControlKind::SequenceWithMemory);
  if (name == "Fallback") return ControlAnalyzer(context_).analyze(element, ControlKind::Fallback);
  if (name == "Parallel") return ControlAnalyzer(context_).analyze_parallel(element);
  if (name == "ParallelAll") return ControlAnalyzer(context_).analyze_parallel_all(element);

  if (name == "Inverter") return DecoratorAnalyzer(context_).analyze(element, DecoratorKind::Inverter);
  if (name == "ForceSuccess") return DecoratorAnalyzer(context_).analyze(element, DecoratorKind::ForceSuccess);
  if (name == "ForceFailure") return DecoratorAnalyzer(context_).analyze(element, DecoratorKind::ForceFailure);
  if (name == "KeepRunningUntilFailure") return DecoratorAnalyzer(context_).analyze(element, DecoratorKind::KeepRunningUntilFailure);
  if (name == "Repeat") return DecoratorAnalyzer(context_).analyze_repeat(element);
  if (name == "Retry" || name == "RetryUntilSuccessful") return DecoratorAnalyzer(context_).analyze_retry(element);
  if (name == "Timeout") return DecoratorAnalyzer(context_).analyze_timeout(element);
  if (name == "Delay") return DecoratorAnalyzer(context_).analyze_delay(element);

  if (name == "Script") return ScriptAnalyzer(context_).analyze(element);
  if (name == "If") return IfAnalyzer(context_).analyze_if(element);
  if (name == "While") return IfAnalyzer(context_).analyze_while(element);
  if (name == "IfElse") return IfElseAnalyzer(context_).analyze(element);
  if (SwitchAnalyzer::is_switch(name)) return SwitchAnalyzer(context_).analyze(element);

  if (name == "ReactiveSequence" || name == "ReactiveFallback") {
    fail(element, "<" + name + "> was removed: guard the work with <While if=\"...\"> (conditions are called inside the expression)");
  }

  if (name == "Condition") fail(element, "<Condition> was removed: use <If if=\"...\" else=\"Failure\"> around the work instead");
  if (name == "Precondition") fail(element, "<Precondition> was removed: use <If if=\"...\" else=\"Failure\">");

  if (name == "Tree" || name == "Kodama" || name == "Variable") fail(element, "<" + name + "> is not allowed here");

  return RegisteredNodeAnalyzer(context_).analyze(element);
}

std::unique_ptr<ir::Node> NodeAnalyzer::analyze_only_child(const xml::Element& element) const {
  if (element.children.size() != 1) fail(element, "<" + element.name + "> must have exactly one child");
  return analyze(element.children[0]);
}

std::vector<std::unique_ptr<ir::Node>> NodeAnalyzer::analyze_children(const xml::Element& element) const {
  std::vector<std::unique_ptr<ir::Node>> children;
  for (auto& child : element.children) children.push_back(analyze(child));
  return children;
}

}  // namespace kodama::builder
