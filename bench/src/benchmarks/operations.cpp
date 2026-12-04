#include <string>
#include <vector>

#include "benchmarks/benchmarks.hpp"
#include "common/measure.hpp"
#include "common/report.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"

namespace {

// trees/{btcpp,kodama}/operations/<file>.xml のツリー <label><size> を両エンジンで作り、1 tick の時間を比べる。
// size が 0 のケースは、ツリーの id が label のまま
struct Case {
  const char* file;
  const char* label;
  int size;
};

std::vector<Case> cases() {
  std::vector<Case> cases;

  cases.push_back({ "traverse", "Leaf", 0 });
  for (int size : { 1, 16, 256, 1024 }) cases.push_back({ "traverse", "Wide", size });
  for (int size : { 1, 16, 64, 200 }) cases.push_back({ "traverse", "Deep", size });

  for (int size : { 1, 64, 200 }) cases.push_back({ "resume", "Deep", size });

  for (const char* label : { "Sequence", "ReactivePure", "ReactiveImpure" })
    for (int size : { 1, 16, 64, 256 }) cases.push_back({ "guard", label, size });

  for (const char* label : { "ReadBlackboard", "ReadLiteral", "Write" }) cases.push_back({ "port", label, 0 });
  for (const char* label : { "StartAndSucceed", "Halt" }) cases.push_back({ "lifecycle", label, 0 });
  cases.push_back({ "decorator", "TimeoutNoop", 0 });

  return cases;
}

}  // namespace

void bench_operations() {
  for (const Case& benchmark_case : cases()) {
    const std::string file = std::string("operations/") + benchmark_case.file;
    const std::string tree =
        benchmark_case.size ? benchmark_case.label + std::to_string(benchmark_case.size) : benchmark_case.label;

    kodama_engine::Tree kodama_tree(file, tree);
    btcpp_engine::Tree btcpp_tree(file, tree, kodama_tree.variables());

    Result btcpp_result = measure([&] { btcpp_tree.tick(); });
    Result kodama_result = measure([&] { kodama_tree.tick(); });

    print_row(benchmark_case.file, benchmark_case.label, benchmark_case.size, btcpp_result, kodama_result);
  }
}
