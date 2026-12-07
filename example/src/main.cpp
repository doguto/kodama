#include <kodama/kodama.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "nodes.hpp"
#include "world.hpp"

using namespace kodama;
using std::chrono::milliseconds;

namespace {

// ROS のコールバックなど、tick スレッドの外から値が届く部分の代わり
void run_sensors(Tree& tree, World& world, const std::atomic<bool>& stop) {
  double battery = 1.0;

  for (int cycle = 1; !stop; cycle++) {
    std::this_thread::sleep_for(milliseconds(50));

    battery = std::clamp(battery + (world.charging ? 0.06 : -0.02), 0.0, 1.0);
    if (cycle % 10 == 0) world.item_present = true;

    bool item_visible = world.item_present;
    tree.post<double>("battery", battery);
    tree.post<bool>("item_visible", item_visible);
    tree.wake();
  }
}

}  // namespace

int main() {
  const int64_t goal = 5;

  World robot_world;

  TreeBuilder builder;
  builder.register_condition<IsBatteryLow>("IsBatteryLow");
  builder.register_node<MoveTo>("MoveTo");
  builder.register_node<WaitForItem>("WaitForItem");
  builder.register_node<Grasp>("Grasp", std::ref(robot_world));
  builder.register_node<Charge>("Charge", std::ref(robot_world));

  // ツリーごとにファイルを分け、まとめて渡す。SubTree はファイルをまたいで引ける
  const std::vector<std::string> paths = {"trees/main.xml", "trees/pick_up.xml", "trees/recharge.xml"};
  std::vector<std::string> texts;
  for (const std::string& path : paths) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    texts.push_back(text.str());
  }

  std::vector<TreeSource> sources;
  for (size_t index = 0; index < paths.size(); index++) sources.push_back({texts[index], paths[index]});
  auto tree_pointer = builder.build(sources, "Main");
  Tree& tree = *tree_pointer;
  Blackboard& black_board = tree.blackboard();

  std::atomic<bool> stop{false};
  std::thread sensors([&] { run_sensors(tree, robot_world, stop); });

  while (black_board.get<int64_t>("delivered") < goal) {
    if (tree.tick() != Status::Running) tree.initialize();
    tree.sleep(milliseconds(1));
  }
  std::cout << "delivered " << goal << " items" << std::endl;

  stop = true;
  sensors.join();
  tree.halt();
}
