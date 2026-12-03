#include <kodama/kodama.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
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

  World world;
  Registry registry;

  registry.add<IsBatteryLow>("IsBatteryLow");
  registry.add<MoveTo>("MoveTo");
  registry.add<WaitForItem>("WaitForItem");
  registry.add("Grasp", [&world](Binder& binder) { return std::make_unique<Grasp>(binder, world); });
  registry.add("Charge", [&world](Binder& binder) { return std::make_unique<Charge>(binder, world); });

  auto black_board = std::make_shared<Blackboard>();
  TreeFile file = TreeFile::load("trees/delivery.xml");
  Tree tree(file.main(), registry, black_board);

  std::atomic<bool> stop{false};
  std::thread sensors([&] { run_sensors(tree, world, stop); });

  while (black_board->get<int64_t>("delivered") < goal) {
    tree.tick();
    tree.sleep(milliseconds(10));
  }
  std::cout << "delivered " << goal << " items" << std::endl;

  stop = true;
  sensors.join();
  tree.halt();
}
