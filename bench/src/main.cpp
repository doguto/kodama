// kodama と他の BT ライブラリを、同じ動きのツリーで比較し、CSV を標準出力に書く.
// BT.CPP・kodama は trees/ の XML を読み、XML を読めないライブラリは同じ動きのツリーをコードで組み立てる
#include <algorithm>
#include <cctype>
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

// kodama の最適化の扱い
enum class Optimization {
  On,    // 最適化あり
  Off,   // 最適化を切る. 入れ子などの構造そのもののコストを見る
  Both,  // 両方を計測し、最適化なしを kodama_unoptimized として書く
};

struct Case {
  std::string group;
  std::string label;
  int size;
  Optimization optimization = Optimization::On;
  // true なら根が終わるまで tick した時間（1周）を、false なら 1 tick の時間を計る
  bool until_completion = false;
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
  kodama_engine::Tree kodama_tree(file, id, benchmark_case.optimization != Optimization::Off);
  btcpp_engine::Tree btcpp_tree(file, id, kodama_tree.variables());
  run(kodama_tree, "kodama");
  if (benchmark_case.optimization == Optimization::Both) {
    kodama_engine::Tree unoptimized(file, id, false);
    run(unoptimized, "kodama_unoptimized");
  }
  run(btcpp_tree, "btcpp");
  if (auto tree = build<bt_cc_engine::Tree>(benchmark_case, kodama_tree.variables())) run(*tree, "bt_cc");
  if (auto tree = build<brain_tree_engine::Tree>(benchmark_case, kodama_tree.variables())) run(*tree, "brain_tree");
  if (auto tree = build<beehive_engine::Tree>(benchmark_case, kodama_tree.variables())) run(*tree, "beehive");
}

}  // namespace

int main(int argc, char** argv) {
  // 引数でグループを指定したら、そのグループだけを測る（例: bench_compare shooter team）
  const std::vector<std::string> only(argv + 1, argv + argc);
  auto selected = [&](const std::string& group) { return only.empty() || std::find(only.begin(), only.end(), group) != only.end(); };

  std::printf("group,label,n,engine,ns,allocations\n");

  std::vector<Case> operations;
  operations.push_back({ "leaf", "Leaf", 0 });
  for (int size : { 1, 16, 256, 1024 }) operations.push_back({ "wide", "Sequence", size, Optimization::On, true });
  // BT.CPP は XML の入れ子を 256 段までしか読めないので、深さは 200 まで
  for (const char* label : { "Sequence", "Check" })
    for (int size : { 1, 16, 64, 200 }) operations.push_back({ "depth", label, size, Optimization::Off });
  for (int size : { 1, 16, 64, 256 }) operations.push_back({ "script", "Sequence", size, Optimization::Both, true });
  for (int size : { 1, 16, 64, 200 }) operations.push_back({ "subtree", "Nest", size, Optimization::Both });

  for (const Case& benchmark_case : operations) {
    if (!selected(benchmark_case.group)) continue;
    const std::string id = benchmark_case.size ? benchmark_case.label + std::to_string(benchmark_case.size) : benchmark_case.label;
    each_engine(benchmark_case, "operations/" + benchmark_case.group, id, [&](auto& tree, const char* engine) {
      Result result = benchmark_case.until_completion ? measure([&] { while (!tree.tick()) {} }) : measure([&] { tree.tick(); });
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
  if (selected("delivery")) each_engine(delivery, "scenarios/delivery", "Delivery", [&](auto& tree, const char* engine) {
    print_latency(delivery, engine, run_delivery(tree, engine));
  });

  const Case robot{ "robot", "", 0 };
  if (selected("robot")) each_engine(robot, "scenarios/robot", "Robot", [&](auto& tree, const char* engine) {
    print_latency(robot, engine, run_robot(tree));
  });

  // 独自ロボコン. kodama は最適化なしと、すぐ終わる計算を Action にした版（kodama_all_action）も測る
  for (const std::string& name : contest::names) {
    if (!selected(name)) continue;
    const contest::Spec spec = contest::load(name);
    const std::string id = char(std::toupper(name[0])) + name.substr(1);
    const std::string file = "contests/" + name;
    const Case contest_case{ name, "", 0, Optimization::Both };
    each_engine(contest_case, file, id, [&](auto& tree, const char* engine) {
      print_latency(contest_case, engine, run_contest(tree, spec, engine));
    });
    kodama_engine::Tree all_action(file, id, true, false);
    print_latency(contest_case, "kodama_all_action", run_contest(all_action, spec, "kodama_all_action"));
  }

  return 0;
}
