// kodama vs BehaviorTree.CPP — 同じシナリオ・同じマシン・同じバイナリで比較し、CSV を標準出力に書く
#include "common/report.hpp"
#include "scenarios/scenarios.hpp"

int main() {
  print_header();
  bench_width();
  bench_depth();
  bench_depth_running();
  bench_running_conditions();
  bench_single_nodes();
  bench_robot_tree();
  return 0;
}
