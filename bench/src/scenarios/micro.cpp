#include <string>

#include "common/measure.hpp"
#include "common/report.hpp"
#include "common/tree_spec.hpp"
#include "engines/btcpp/tree.hpp"
#include "engines/kodama/tree.hpp"
#include "scenarios/scenarios.hpp"

namespace {

// build は bt::Tree と kd::Tree の両方で呼ばれ、同じ構造を組み立てる
template <class Build>
void compare(const char* group, const std::string& label, int n, Build&& build) {
  bt::Tree a;
  kd::Tree b;
  build(a);
  build(b);
  a.finalize();
  b.finalize();
  Result ra = measure([&] { a.tick(); });
  Result rb = measure([&] { b.tick(); });
  print_row(group, label, n, ra, rb);
}

template <class T>
void nested_sequence(T& t, int depth, const char* leaf) {
  for (int i = 0; i < depth; i++) t.begin(Control::Sequence);
  t.leaf(leaf);
  for (int i = 0; i < depth; i++) t.end();
}

}  // namespace

void bench_width() {
  for (int n : { 1, 16, 256, 1024 }) {
    compare("width", "Sequence+Noop", n, [&](auto& t) {
      t.begin(Control::Sequence);
      for (int i = 0; i < n; i++) t.leaf("Noop");
      t.end();
    });
  }
}

void bench_depth() {
  for (int d : { 1, 16, 64, 200 })
    compare("depth", "nested_Sequence", d, [&](auto& t) { nested_sequence(t, d, "Noop"); });
}

void bench_depth_running() {
  for (int d : { 1, 64, 200 })
    compare("depth_running", "nested_Sequence_RUNNING", d, [&](auto& t) { nested_sequence(t, d, "Running"); });
}

void bench_running_conds() {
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
  for (int n : { 1, 16, 64, 256 }) {
    for (const auto& v : variants) {
      compare("running_conds", v.label, n, [&](auto& t) {
        t.set("x", 1);
        t.begin(v.control);
        for (int i = 0; i < n; i++) t.leaf(v.leaf, { { "x", "{x}" } });
        t.leaf("Running");
        t.end();
      });
    }
  }
}

void bench_single_nodes() {
  compare("leaf", "Noop", 1, [](auto& t) { t.leaf("Noop"); });
  compare("leaf", "ReadInt {k}", 1, [](auto& t) {
    t.set("k", 42);
    t.leaf("ReadInt", { { "in", "{k}" } });
  });
  compare("leaf", "ReadInt literal", 1, [](auto& t) { t.leaf("ReadInt", { { "in", "42" } }); });
  compare("leaf", "Timeout(Noop)", 1, [](auto& t) {
    t.begin(Control::Timeout, 100000);
    t.leaf("Noop");
    t.end();
  });
}
