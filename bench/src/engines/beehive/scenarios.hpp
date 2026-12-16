#pragma once
#include <optional>

#include "common/measure.hpp"
#include "scenarios/robot.hpp"

namespace beehive_engine {

// ロボコンのシナリオを、ROS 2 のノードで beehive を使うときと同じ形で回す. beehive で書けないルールなら nullopt
std::optional<Latency> run_scenario(scenario::Rule rule);

}  // namespace beehive_engine
