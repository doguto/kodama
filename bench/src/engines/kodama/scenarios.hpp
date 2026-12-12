#pragma once
#include "common/measure.hpp"
#include "scenarios/robot.hpp"

namespace kodama_engine {

// ロボコンのシナリオを、ROS 2 のノードで kodama を使うときと同じ形で回す. optimize が false なら最適化を切る
Latency run_scenario(scenario::Rule rule, bool optimize, const char* engine);

}  // namespace kodama_engine
