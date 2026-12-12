#include "engines/kodama/scenarios.hpp"

#include <kodama/kodama.hpp>

#include <cctype>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include "engines/kodama/nodes/is_battery_low.hpp"
#include "engines/kodama/robot/aim.hpp"
#include "engines/kodama/robot/charge.hpp"
#include "engines/kodama/robot/detect.hpp"
#include "engines/kodama/robot/gripper.hpp"
#include "engines/kodama/robot/navigate_to.hpp"
#include "engines/kodama/robot/wait_for.hpp"
#include "scenarios/run.hpp"

namespace kodama_engine {

Latency run_scenario(scenario::Rule rule, bool optimize, const char* engine) {
  const std::string name = scenario::rule_names[static_cast<int>(rule)];
  scenario::Robot robot(rule);

  kodama::TreeBuilder builder;
  builder.set_optimization(optimize);
  builder.register_condition<IsBatteryLow>("IsBatteryLow");
  builder.register_node<robot::NavigateTo>("NavigateTo", std::ref(robot));
  builder.register_node<robot::LineTrace>("LineTrace", std::ref(robot));
  builder.register_node<robot::Aim>("Aim", std::ref(robot));
  builder.register_node<robot::MoveArm>("MoveArm", std::ref(robot));
  builder.register_node<robot::WaitFor>("WaitFor");
  builder.register_node<robot::Charge>("Charge", std::ref(robot));
  builder.register_node<robot::Grasp>("Grasp", std::ref(robot));
  builder.register_node<robot::Release>("Release", std::ref(robot));
  builder.register_node<robot::Shoot>("Shoot", std::ref(robot));
  builder.register_node<robot::DetectTarget>("DetectTarget", std::ref(robot));
  builder.register_node<robot::DetectColor>("DetectColor", std::ref(robot));

  const std::string path = std::string(BENCH_TREE_DIRECTORY) + "/kodama/scenarios/" + name + ".xml";
  std::ifstream in(path, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  const std::string id = char(std::toupper(name[0])) + name.substr(1);
  auto tree = builder.build({ { text.str(), path } }, id);

  return scenario::run(
      name.c_str(), engine, robot,
      [&] {
        if (tree->tick() != kodama::Status::Running) tree->initialize();
      },
      // 購読コールバックからは post で送り、次の tick の先頭で反映される
      [&](const std::vector<scenario::Reading>& readings) {
        for (const scenario::Reading& reading : readings) {
          if (reading.text) {
            tree->post<std::string>(reading.key, reading.text);
          } else if (reading.is_bool) {
            tree->post<bool>(reading.key, reading.value != 0);
          } else {
            tree->post<int64_t>(reading.key, reading.value);
          }
        }
      });
}

}  // namespace kodama_engine
