#include "builder/analyzer/node/node_analyzer.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/node/control_analyzer.hpp"
#include "builder/analyzer/node/decorator_analyzer.hpp"
#include "builder/analyzer/node/delay_analyzer.hpp"
#include "builder/analyzer/node/if_analyzer.hpp"
#include "builder/analyzer/node/if_else_analyzer.hpp"
#include "builder/analyzer/node/parallel_all_analyzer.hpp"
#include "builder/analyzer/node/parallel_analyzer.hpp"
#include "builder/analyzer/node/registered_node_analyzer.hpp"
#include "builder/analyzer/node/repeat_analyzer.hpp"
#include "builder/analyzer/node/retry_analyzer.hpp"
#include "builder/analyzer/node/script_analyzer.hpp"
#include "builder/analyzer/node/subtree_analyzer.hpp"
#include "builder/analyzer/node/switch_analyzer.hpp"
#include "builder/analyzer/node/timeout_analyzer.hpp"
#include "builder/analyzer/node/while_analyzer.hpp"

namespace kodama::builder {

using ir::ControlKind;
using ir::DecoratorKind;

std::unique_ptr<ir::Node> NodeAnalyzer::analyze(const xml::Element& element) const {
  const std::string& name = element.name;

  if (name == "SubTree") return SubTreeAnalyzer(context_).analyze(element);

  if (name == "Sequence") return ControlAnalyzer(context_, ControlKind::Sequence).analyze(element);
  if (name == "SequenceWithMemory") return ControlAnalyzer(context_, ControlKind::SequenceWithMemory).analyze(element);
  if (name == "Fallback") return ControlAnalyzer(context_, ControlKind::Fallback).analyze(element);
  if (name == "Parallel") return ParallelAnalyzer(context_).analyze(element);
  if (name == "ParallelAll") return ParallelAllAnalyzer(context_).analyze(element);

  if (name == "Inverter") return DecoratorAnalyzer(context_, DecoratorKind::Inverter).analyze(element);
  if (name == "ForceSuccess") return DecoratorAnalyzer(context_, DecoratorKind::ForceSuccess).analyze(element);
  if (name == "ForceFailure") return DecoratorAnalyzer(context_, DecoratorKind::ForceFailure).analyze(element);
  if (name == "KeepRunningUntilFailure") return DecoratorAnalyzer(context_, DecoratorKind::KeepRunningUntilFailure).analyze(element);
  if (name == "Repeat") return RepeatAnalyzer(context_).analyze(element);
  if (name == "Retry" || name == "RetryUntilSuccessful") return RetryAnalyzer(context_).analyze(element);
  if (name == "Timeout") return TimeoutAnalyzer(context_).analyze(element);
  if (name == "Delay") return DelayAnalyzer(context_).analyze(element);

  if (name == "Script") return ScriptAnalyzer(context_).analyze(element);
  if (name == "If") return IfAnalyzer(context_).analyze(element);
  if (name == "While") return WhileAnalyzer(context_).analyze(element);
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
  require_only_child(element);
  return analyze(element.children[0]);
}

std::vector<std::unique_ptr<ir::Node>> NodeAnalyzer::analyze_children(const xml::Element& element) const {
  std::vector<std::unique_ptr<ir::Node>> children;
  for (auto& child : element.children) children.push_back(analyze(child));
  return children;
}

}  // namespace kodama::builder
