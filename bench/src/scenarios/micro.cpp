#include <string>
#include <vector>

#include "common/measure.hpp"
#include "common/report.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"
#include "scenarios/scenarios.hpp"

namespace {

// trees/{btcpp,kodama}/<file>.xml の <tree> を両エンジンで作り、1 tick の時間を比べる
struct Case {
  const char* group;
  std::string label;
  int size;
  const char* file;
  std::string tree;
};

std::vector<Case> cases() {
  std::vector<Case> cases;
  for (int size : { 1, 16, 256, 1024 })
    cases.push_back({ "width", "Sequence+Noop", size, "width", "Width" + std::to_string(size) });
  for (int depth : { 1, 16, 64, 200 })
    cases.push_back({ "depth", "nested_Sequence", depth, "depth", "Depth" + std::to_string(depth) });
  for (int depth : { 1, 64, 200 })
    cases.push_back({ "depth_running", "nested_Sequence_RUNNING", depth, "depth", "DepthRunning" + std::to_string(depth) });
  for (int size : { 1, 16, 64, 256 }) {
    cases.push_back({ "running_conds", "Sequence", size, "conditions", "Sequence" + std::to_string(size) });
    cases.push_back({ "running_conds", "ReactiveSequence(pure_memo)", size, "conditions", "ReactivePure" + std::to_string(size) });
    cases.push_back({ "running_conds", "ReactiveSequence(impure)", size, "conditions", "ReactiveImpure" + std::to_string(size) });
  }
  cases.push_back({ "leaf", "Noop", 1, "single_nodes", "SingleNoop" });
  cases.push_back({ "leaf", "ReadInteger {k}", 1, "single_nodes", "ReadIntegerFromVariable" });
  cases.push_back({ "leaf", "ReadInteger literal", 1, "single_nodes", "ReadIntegerFromLiteral" });
  cases.push_back({ "leaf", "Timeout(Noop)", 1, "single_nodes", "TimeoutNoop" });
  return cases;
}

}  // namespace

void bench_micro() {
  for (const Case& benchmark_case : cases()) {
    kodama_engine::Tree kodama_tree(benchmark_case.file, benchmark_case.tree);
    btcpp_engine::Tree btcpp_tree(benchmark_case.file, benchmark_case.tree, kodama_tree.variables());
    Result btcpp_result = measure([&] { btcpp_tree.tick(); });
    Result kodama_result = measure([&] { kodama_tree.tick(); });
    print_row(benchmark_case.group, benchmark_case.label, benchmark_case.size, btcpp_result, kodama_result);
  }
}
