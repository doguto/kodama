#pragma once

// trees/*/operations/ のツリーで、特定の操作の 1 tick を比べる（operations.cpp）
void bench_operations();

// trees/*/scenarios/robot.xml で、実用的なツリーの tick 時間の分布を比べる（robot.cpp）
void bench_robot();
