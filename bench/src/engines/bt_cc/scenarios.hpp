#pragma once
#include "common/measure.hpp"
#include "scenarios/robot.hpp"

namespace bt_cc_engine {

// ロボコンのシナリオを、ROS 2 のノードで bt.cc を使うときと同じ形で回す
Latency run_scenario(scenario::Rule rule);

}  // namespace bt_cc_engine
