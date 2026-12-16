#include "engines/btcpp/scenarios.hpp"

#include <behaviortree_cpp/bt_factory.h>

#include <cctype>
#include <string>

#include "engines/btcpp/nodes/is_battery_low.hpp"
#include "engines/btcpp/robot/aim.hpp"
#include "engines/btcpp/robot/charge.hpp"
#include "engines/btcpp/robot/detect.hpp"
#include "engines/btcpp/robot/gripper.hpp"
#include "engines/btcpp/robot/navigate_to.hpp"
#include "engines/btcpp/robot/wait_for.hpp"
#include "scenarios/run.hpp"

namespace btcpp_engine {

Latency run_scenario(scenario::Rule rule) {
  const std::string name = scenario::rule_names[static_cast<int>(rule)];
  scenario::Robot robot(rule);

  BT::BehaviorTreeFactory factory;
  factory.registerNodeType<IsBatteryLow>("IsBatteryLow");
  factory.registerNodeType<robot::NavigateTo>("NavigateTo", std::ref(robot));
  factory.registerNodeType<robot::LineTrace>("LineTrace", std::ref(robot));
  factory.registerNodeType<robot::Aim>("Aim", std::ref(robot));
  factory.registerNodeType<robot::MoveArm>("MoveArm", std::ref(robot));
  factory.registerNodeType<robot::WaitFor>("WaitFor");
  factory.registerNodeType<robot::Charge>("Charge", std::ref(robot));
  factory.registerNodeType<robot::Grasp>("Grasp", std::ref(robot));
  factory.registerNodeType<robot::Release>("Release", std::ref(robot));
  factory.registerNodeType<robot::Shoot>("Shoot", std::ref(robot));
  factory.registerNodeType<robot::DetectTarget>("DetectTarget", std::ref(robot));
  factory.registerNodeType<robot::DetectColor>("DetectColor", std::ref(robot));
  factory.registerBehaviorTreeFromFile(std::string(BENCH_TREE_DIRECTORY) + "/btcpp/scenarios/" + name + ".xml");

  // ツリーが読み書きする状態の初期値
  auto blackboard = BT::Blackboard::create();
  blackboard->set("battery", int64_t{ 100 });
  blackboard->set("auto_done", false);
  blackboard->set("parked", false);
  for (const char* key : { "red_count", "green_count", "blue_count", "yellow_count", "bonus_count" }) blackboard->set(key, int64_t{ 0 });
  blackboard->set("last_bonus", std::string());
  const std::string id = char(std::toupper(name[0])) + name.substr(1);
  auto tree = factory.createTree(id, blackboard);

  return scenario::run(
      name.c_str(), "btcpp", robot, [&] { tree.tickExactlyOnce(); },
      // 購読コールバックからブラックボードに書く
      [&](const std::vector<scenario::Reading>& readings) {
        for (const scenario::Reading& reading : readings) {
          if (reading.text) {
            blackboard->set<std::string>(reading.key, reading.text);
          } else if (reading.is_bool) {
            blackboard->set<bool>(reading.key, reading.value != 0);
          } else {
            blackboard->set<int64_t>(reading.key, reading.value);
          }
        }
      });
}

}  // namespace btcpp_engine
