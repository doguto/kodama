// kodama vs BehaviorTree.CPP — 同じツリー（trees/）を同じマシン・同じバイナリで比較し、CSV を標準出力に書く
#include "benchmarks/benchmarks.hpp"
#include "common/report.hpp"

int main() {
  print_header();
  bench_operations();
  bench_delivery();
  bench_robot();
  return 0;
}
