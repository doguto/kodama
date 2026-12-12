#pragma once
#include "common/measure.hpp"
#include "scenarios/robot.hpp"

namespace btcpp_engine {

// ロボコンのシナリオを、ROS 2 のノードで BT.CPP を使うときと同じ形で回す
Latency run_scenario(scenario::Rule rule);

}  // namespace btcpp_engine
