#include <string>

#include "common/measure.hpp"
#include "common/report.hpp"
#include "common/tree_spec.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"
#include "scenarios/scenarios.hpp"

namespace {

// build は btcpp_engine::Tree と kodama_engine::Tree の両方で呼ばれ、同じ構造を組み立てる
template <class Build>
void compare(const char* group, const std::string& label, int size, Build&& build) {
  btcpp_engine::Tree btcpp_tree;
  kodama_engine::Tree kodama_tree;
  build(btcpp_tree);
  build(kodama_tree);
  btcpp_tree.finalize();
  kodama_tree.finalize();
  Result first_result = measure([&] { btcpp_tree.tick(); });
  Result second_result = measure([&] { kodama_tree.tick(); });
  print_row(group, label, size, first_result, second_result);
}

template <class T>
void nested_sequence(T& tree, int depth, const char* leaf) {
  for (int index = 0; index < depth; index++) tree.begin(Control::Sequence);
  tree.leaf(leaf);
  for (int index = 0; index < depth; index++) tree.end();
}

}  // namespace

void bench_width() {
  for (int size : { 1, 16, 256, 1024 }) {
    compare("width", "Sequence+Noop", size, [&](auto& tree) {
      tree.begin(Control::Sequence);
      for (int index = 0; index < size; index++) tree.leaf("Noop");
      tree.end();
    });
  }
}

void bench_depth() {
  for (int depth : { 1, 16, 64, 200 })
    compare("depth", "nested_Sequence", depth, [&](auto& tree) { nested_sequence(tree, depth, "Noop"); });
}

void bench_depth_running() {
  for (int depth : { 1, 64, 200 })
    compare("depth_running", "nested_Sequence_RUNNING", depth, [&](auto& tree) { nested_sequence(tree, depth, "Running"); });
}

void bench_running_conditions() {
  struct Variant {
    Control control;
    const char* leaf;
    const char* label;
  };
  const Variant variants[] = {
    { Control::Sequence, "IsPositive", "Sequence" },
    { Control::ReactiveSequence, "IsPositive", "ReactiveSequence(pure_memo)" },
    { Control::ReactiveSequence, "IsPositiveImpure", "ReactiveSequence(impure)" },
  };
  for (int size : { 1, 16, 64, 256 }) {
    for (const auto& variant : variants) {
      compare("running_conds", variant.label, size, [&](auto& tree) {
        tree.set("x", 1);
        tree.begin(variant.control);
        for (int index = 0; index < size; index++) tree.leaf(variant.leaf, { { "x", "{x}" } });
        tree.leaf("Running");
        tree.end();
      });
    }
  }
}

void bench_single_nodes() {
  compare("leaf", "Noop", 1, [](auto& tree) { tree.leaf("Noop"); });
  compare("leaf", "ReadInteger {k}", 1, [](auto& tree) {
    tree.set("k", 42);
    tree.leaf("ReadInteger", { { "in", "{k}" } });
  });
  compare("leaf", "ReadInteger literal", 1, [](auto& tree) { tree.leaf("ReadInteger", { { "in", "42" } }); });
  compare("leaf", "Timeout(Noop)", 1, [](auto& tree) {
    tree.begin(Control::Timeout, 100000);
    tree.leaf("Noop");
    tree.end();
  });
}
