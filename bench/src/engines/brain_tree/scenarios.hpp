#pragma once
#include "common/measure.hpp"
#include "scenarios/robot.hpp"

namespace brain_tree_engine {

// ロボコンのシナリオを、ROS 2 のノードで BrainTree を使うときと同じ形で回す
Latency run_scenario(scenario::Rule rule);

}  // namespace brain_tree_engine
