#pragma once

// trees/*/operations/ のツリーで、特定の操作の 1 tick を比べる（operations.cpp）
void bench_operations();

// trees/*/scenarios/delivery.xml で、example と同じ形の普通のツリーの tick 時間の分布を比べる（delivery.cpp）
void bench_delivery();

// trees/*/scenarios/robot.xml で、Reactive な条件の多いツリーの tick 時間の分布を比べる（robot.cpp）
void bench_robot();
