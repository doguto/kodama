// kodama と他の BT ライブラリを、同じ動きのツリーで比較し、CSV を標準出力に書く.
// BT.CPP・kodama は trees/ の XML を読み、XML を読めないライブラリは同じ動きのツリーをコードで組み立てる
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "benchmarks/scenarios.hpp"
#include "common/measure.hpp"
#include "engines/beehive/tree.hpp"
#include "engines/brain_tree/tree.hpp"
#include "engines/bt_cc/tree.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"

namespace {

struct Case {
  std::string group;
  std::string label;
  int size;
};

void print_row(const Case& benchmark_case, const std::string& label, const char* engine, double nanoseconds, double allocations) {
  std::printf(
      "%s,%s,%d,%s,%.1f,%.2f\n",
      benchmark_case.group.c_str(),
      label.c_str(),
      benchmark_case.size,
      engine,
      nanoseconds,
      allocations);
  std::fflush(stdout);
}

// XML を読めないライブラリのツリーを組み立て、kodama の <Variable> の初期値を入れる. 組み立てられないケースは nullptr
template <class Tree>
std::unique_ptr<Tree> build(const Case& benchmark_case, const Variables& variables) {
  auto tree = std::make_unique<Tree>();
  if (!tree->build(benchmark_case.group, benchmark_case.label, benchmark_case.size)) return nullptr;
  for (const auto& [key, value] : variables) tree->set(key, value);
  return tree;
}

// 1つのケースを全エンジンで計測する. run(tree, engine) が計測し、行を書く
template <class Run>
void each_engine(const Case& benchmark_case, const std::string& file, const std::string& id, Run&& run) {
  kodama_engine::Tree kodama_tree(file, id);
  btcpp_engine::Tree btcpp_tree(file, id, kodama_tree.variables());
  run(kodama_tree, "kodama");
  run(btcpp_tree, "btcpp");
  if (auto tree = build<bt_cc_engine::Tree>(benchmark_case, kodama_tree.variables())) run(*tree, "bt_cc");
  if (auto tree = build<brain_tree_engine::Tree>(benchmark_case, kodama_tree.variables())) run(*tree, "brain_tree");
  if (auto tree = build<beehive_engine::Tree>(benchmark_case, kodama_tree.variables())) run(*tree, "beehive");
}

}  // namespace

int main() {
  std::printf("group,label,n,engine,ns,allocations\n");

  std::vector<Case> operations;
  operations.push_back({ "traverse", "Leaf", 0 });
  for (int size : { 1, 16, 256, 1024 }) operations.push_back({ "traverse", "Wide", size });
  for (int size : { 1, 16, 64, 200 }) operations.push_back({ "traverse", "Deep", size });
  for (int size : { 1, 64, 200 }) operations.push_back({ "resume", "Deep", size });
  for (const char* label : { "Sequence", "Reactive" })
    for (int size : { 1, 16, 64, 256 }) operations.push_back({ "guard", label, size });
  for (const char* label : { "ReadBlackboard", "Write" }) operations.push_back({ "port", label, 0 });
  for (const char* label : { "StartAndSucceed", "Halt" }) operations.push_back({ "lifecycle", label, 0 });
  operations.push_back({ "decorator", "TimeoutNoop", 0 });

  for (const Case& benchmark_case : operations) {
    const std::string id = benchmark_case.size ? benchmark_case.label + std::to_string(benchmark_case.size) : benchmark_case.label;
    each_engine(benchmark_case, "operations/" + benchmark_case.group, id, [&](auto& tree, const char* engine) {
      Result result = measure([&] { tree.tick(); });
      print_row(benchmark_case, benchmark_case.label, engine, result.nanoseconds, result.allocations);
    });
  }

  auto print_latency = [](const Case& benchmark_case, const char* engine, const Latency& result) {
    print_row(benchmark_case, "mean", engine, result.mean, result.allocations);
    print_row(benchmark_case, "p50", engine, result.percentile_50, result.allocations);
    print_row(benchmark_case, "p99", engine, result.percentile_99, result.allocations);
    print_row(benchmark_case, "p99.9", engine, result.percentile_999, result.allocations);
    print_row(benchmark_case, "max", engine, result.max, result.allocations);
  };

  const Case delivery{ "delivery", "", 0 };
  each_engine(delivery, "scenarios/delivery", "Delivery", [&](auto& tree, const char* engine) {
    print_latency(delivery, engine, run_delivery(tree, engine));
  });

  const Case robot{ "robot", "", 0 };
  each_engine(robot, "scenarios/robot", "Robot", [&](auto& tree, const char* engine) {
    print_latency(robot, engine, run_robot(tree));
  });

  return 0;
}
