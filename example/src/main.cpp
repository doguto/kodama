#include <kodama/kodama.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <thread>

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
    tree.post([battery, item_visible](Blackboard& black_board) {
      black_board.set("battery", battery);
      black_board.set("item_visible", item_visible);
    });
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

  std::ifstream in("trees/delivery.xml", std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  auto tree_pointer = builder.build(text.str(), "Main", nullptr, "trees/delivery.xml");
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
