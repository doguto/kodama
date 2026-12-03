// kodama vs BehaviorTree.CPP — 同じツリー（trees/）を同じマシン・同じバイナリで比較し、CSV を標準出力に書く
#include "common/report.hpp"
#include "scenarios/scenarios.hpp"

int main() {
  print_header();
  bench_micro();
  bench_robot_tree();
  return 0;
}
