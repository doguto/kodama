#pragma once

// 小さなツリーで、ノード数や深さごとの 1 tick を比べる（micro.cpp）
void bench_micro();

// 典型的なロボットのツリーで、tick 時間の分布を比べる（robot_tree.cpp）
void bench_robot_tree();
